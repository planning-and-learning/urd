# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

import os
import platform
import re
import shutil
import subprocess
import tempfile
import textwrap
from importlib import metadata as importlib_metadata
from pathlib import Path

import pyurd_native


def _check_distribution_compliance() -> None:
    prefix = pyurd_native.native_prefix()
    license_dir = prefix / "share" / "licenses"
    expected_license_files = {
        "argparse/LICENSE",
        "benchmark/LICENSE",
        "boost/LICENSE_1_0.txt",
        "cista/LICENSE",
        "fmt/LICENSE",
        "googletest/LICENSE",
        "gtl/LICENSE",
        "gtl/license_folly",
        "gtl/license_lamerman",
        "icu/LICENSE",
        "mpich/COPYRIGHT",
        "mpich/LICENSE.json-c",
        "mpich/LICENSE.libfabric",
        "mpich/THIRD_PARTY_NOTICES.libfabric",
        "nanobind/LICENSE",
        "nanobind/robin_map/LICENSE",
        "nauty/COPYRIGHT",
        "nauty/LICENSE-2.0.txt",
        "oneTBB/LICENSE.txt",
        "oneTBB/third-party-programs.txt",
        "tomlplusplus/LICENSE",
        "z3/LICENSE.txt",
    }
    actual_license_files = {
        path.relative_to(license_dir).as_posix()
        for path in license_dir.rglob("*")
        if path.is_file()
    }
    assert actual_license_files == expected_license_files
    assert (prefix / "share" / "CORRESPONDING_SOURCE.md").is_file()
    assert (prefix / "share" / "SOURCES.json").is_file()
    assert "Modified by the Yggdrasil project on 2026-08-13" in (
        prefix / "include" / "gtl" / "btree.hpp"
    ).read_text(encoding="utf-8")

    distribution = importlib_metadata.distribution("pyurd-native")
    assert distribution.metadata["License-Expression"] == "AGPL-3.0-only"
    assert distribution.metadata.get_all("License-File") == ["native/LICENSE"]
    assert any(
        str(path).endswith(".dist-info/licenses/native/LICENSE")
        for path in distribution.files or ()
    )


def _check_needed_libraries(directories: list[Path]) -> None:
    """The libraries need only each other and what every Linux system has (the build container has more)."""
    libraries = [path for directory in directories for path in directory.rglob("*.so*") if path.is_file()]
    system = ("ld-linux", "libc.", "libdl.", "libgcc_s.", "libm.", "libpthread.", "librt.", "libstdc++.", "libz.")
    shipped = {path.name for path in libraries}
    for library in libraries:
        dynamic = subprocess.run(["readelf", "-d", str(library)], check=True, capture_output=True, text=True).stdout
        needed = re.findall(r"\(NEEDED\).*\[(.+)\]", dynamic)
        missing = [name for name in needed if name not in shipped and not name.startswith(system)]
        assert not missing, f"{library.name} needs {missing}"


def _run_smoke_test(root: Path) -> None:
    _check_distribution_compliance()
    prefix = pyurd_native.native_prefix()
    mpicxx = prefix / "bin" / "mpicxx"
    mpiexec = prefix / "bin" / "mpiexec"
    for tool in (
        prefix / "bin" / "mpicc",
        mpicxx,
        mpiexec,
        prefix / "bin" / "hydra_pmi_proxy",
    ):
        assert tool.is_file()
        assert os.access(tool, os.X_OK)

    assert not list(prefix.glob("lib*/libtbbbind*"))
    if platform.system() == "Linux":
        repaired_libraries = prefix.parent / "pyurd_native.libs"
        assert not any(
            path.name.startswith(("libcap-", "libhwloc-", "libudev-"))
            for path in repaired_libraries.glob("*")
        )
        _check_needed_libraries([prefix, repaired_libraries])

    source_dir = root / "src"
    build_dir = root / "build"
    source_dir.mkdir()
    (source_dir / "CMakeLists.txt").write_text(
        textwrap.dedent(
            """\
            cmake_minimum_required(VERSION 3.21)
            project(pyurd_mpi_smoke CXX)

            set(CMAKE_CXX_STANDARD 20)
            set(CMAKE_CXX_STANDARD_REQUIRED ON)
            set(MPI_CXX_SKIP_MPICXX ON)
            find_package(MPI REQUIRED COMPONENTS CXX)
            find_package(Boost CONFIG REQUIRED COMPONENTS locale mpi serialization
                PATHS "${MPI_HOME}" NO_DEFAULT_PATH)
            find_package(TBB CONFIG REQUIRED PATHS "${MPI_HOME}" NO_DEFAULT_PATH)

            add_executable(mpi_smoke main.cpp)
            target_link_libraries(mpi_smoke PRIVATE
                MPI::MPI_CXX Boost::locale Boost::mpi Boost::serialization TBB::tbb)

            add_executable(mpi_poll poll.cpp)
            target_link_libraries(mpi_poll PRIVATE MPI::MPI_CXX)
            """
        ),
        encoding="utf-8",
    )
    (source_dir / "main.cpp").write_text(
        textwrap.dedent(
            """\
            #include <boost/mpi.hpp>
            #include <boost/locale.hpp>
            #include <boost/serialization/vector.hpp>
            #include <oneapi/tbb/task_arena.h>

            #include <vector>

            struct State
            {
                std::vector<int> values;

                template<typename Archive>
                void serialize(Archive& archive, unsigned)
                {
                    archive & values;
                }
            };

            int main(int argc, char** argv)
            {
                boost::mpi::environment environment(
                    argc, argv, boost::mpi::threading::multiple);
                boost::mpi::communicator world;
                oneapi::tbb::task_arena arena(1);
                arena.execute([] {});
                boost::locale::generator generator;
                const auto locale = generator("en_US.UTF-8");
                if (boost::locale::normalize("e\\xcc\\x81", boost::locale::norm_nfc, locale) != "\\xc3\\xa9") {
                    return 4;
                }
                if (boost::locale::fold_case("Stra\\xc3\\x9f" "e", locale) != "strasse") {
                    return 5;
                }
                if (
                    boost::mpi::environment::thread_level()
                        != boost::mpi::threading::multiple
                    || world.size() != 2
                ) {
                    return 1;
                }

                if (world.rank() == 0) {
                    world.send(1, 0, State {{1, 2, 3}});
                    int acknowledged = 0;
                    world.recv(1, 1, acknowledged);
                    return acknowledged == 1 ? 0 : 2;
                }

                State state;
                world.recv(0, 0, state);
                const int acknowledged = state.values == std::vector<int> {1, 2, 3};
                world.send(0, 1, acknowledged);
                return acknowledged == 1 ? 0 : 3;
            }
            """
        ),
        encoding="utf-8",
    )

    # Polling, as a distributed search does it: every process sends to every other without blocking, a small and a large
    # message, and probes for theirs; a round (MPI_Iallgather) then finds that all were received.
    (source_dir / "poll.cpp").write_text(
        textwrap.dedent(
            """\
            #include <mpi.h>

            #include <numeric>
            #include <vector>

            int main()
            {
                int provided = 0;
                MPI_Init_thread(nullptr, nullptr, MPI_THREAD_SERIALIZED, &provided);
                int rank = 0;
                int size = 0;
                MPI_Comm_rank(MPI_COMM_WORLD, &rank);
                MPI_Comm_size(MPI_COMM_WORLD, &size);
                if (provided < MPI_THREAD_SERIALIZED || size != 4)
                    MPI_Abort(MPI_COMM_WORLD, 1);

                const std::vector<std::vector<char>> messages { std::vector<char>(8, char(rank)), std::vector<char>(1 << 22, char(rank)) };
                std::vector<MPI_Request> sends;
                for (int target = 0; target < size; ++target)
                    for (int tag = 0; target != rank && tag < 2; ++tag)
                        MPI_Isend(messages[tag].data(), int(messages[tag].size()), MPI_BYTE, target, tag, MPI_COMM_WORLD, &sends.emplace_back());

                int received = 0;
                while (received < 2 * (size - 1))
                {
                    int found = 0;
                    MPI_Status status;
                    MPI_Iprobe(MPI_ANY_SOURCE, MPI_ANY_TAG, MPI_COMM_WORLD, &found, &status);
                    if (!found)
                        continue;
                    int count = 0;
                    MPI_Get_count(&status, MPI_BYTE, &count);
                    std::vector<char> bytes(count);
                    MPI_Recv(bytes.data(), count, MPI_BYTE, status.MPI_SOURCE, status.MPI_TAG, MPI_COMM_WORLD, MPI_STATUS_IGNORE);
                    if (bytes != std::vector<char>(messages[status.MPI_TAG].size(), char(status.MPI_SOURCE)))
                        MPI_Abort(MPI_COMM_WORLD, 2);
                    ++received;
                }
                MPI_Waitall(int(sends.size()), sends.data(), MPI_STATUSES_IGNORE);

                std::vector<int> all(size);
                MPI_Request round;
                MPI_Iallgather(&received, 1, MPI_INT, all.data(), 1, MPI_INT, MPI_COMM_WORLD, &round);
                for (int done = 0; !done;)
                    MPI_Test(&round, &done, MPI_STATUS_IGNORE);
                if (std::accumulate(all.begin(), all.end(), 0) != 2 * size * (size - 1))
                    MPI_Abort(MPI_COMM_WORLD, 3);
                MPI_Finalize();
            }
            """
        ),
        encoding="utf-8",
    )

    cmake = "cmake"
    subprocess.run(
        [
            cmake,
            "-S",
            str(source_dir),
            "-B",
            str(build_dir),
            f"-DCMAKE_PREFIX_PATH={prefix}",
            f"-DMPI_HOME={prefix}",
        ],
        check=True,
    )
    subprocess.run([cmake, "--build", str(build_dir), "--parallel", "2"], check=True)
    subprocess.run(
        [mpiexec, "-n", "2", build_dir / "mpi_smoke"],
        check=True,
        timeout=60,
    )
    subprocess.run(
        [mpiexec, "-n", "4", build_dir / "mpi_poll"],
        check=True,
        timeout=60,
    )

    wrapper = subprocess.run(
        [mpicxx, "-show"],
        check=True,
        capture_output=True,
        text=True,
    ).stdout
    assert str(prefix / "include") in wrapper
    assert str(prefix / "lib") in wrapper
    assert "dependencies-build" not in wrapper
    assert "dependencies-install" not in wrapper

    native_libraries = [
        *prefix.glob("lib*/libmpi*"),
        *prefix.glob("lib*/libboost_mpi*"),
        *prefix.glob("lib*/libboost_locale*"),
        *prefix.glob("lib*/libboost_serialization*"),
        *prefix.glob("lib*/libicu*"),
    ]
    tool = shutil.which("otool" if platform.system() == "Darwin" else "readelf")
    if tool is None:
        msg = "otool or readelf is needed to read the libraries' search paths"
        raise RuntimeError(msg)
    for library in native_libraries:
        if platform.system() == "Darwin":
            metadata = subprocess.run(
                [tool, "-L", library],
                check=True,
                capture_output=True,
                text=True,
            ).stdout
        else:
            metadata = subprocess.run(
                [tool, "-d", library],
                check=True,
                capture_output=True,
                text=True,
            ).stdout
        assert "dependencies-build" not in metadata
        assert "dependencies-install" not in metadata


def test_bundled_mpi(tmp_path: Path) -> None:
    _run_smoke_test(tmp_path)


def test_distribution_compliance() -> None:
    _check_distribution_compliance()


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="pyurd-native-") as tmp:
        _run_smoke_test(Path(tmp))
