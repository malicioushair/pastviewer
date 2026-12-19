from pathlib import Path

from conan import ConanFile
from conan.tools.build import cross_building
from conan.tools.cmake import CMake, CMakeDeps, CMakeToolchain, cmake_layout
from conan.tools.files import copy, replace_in_file
from conan.tools.scm import Git


class ValhallaConan(ConanFile):
    name = "valhalla"
    version = "3.9.3"
    license = "MIT"
    homepage = "https://github.com/valhalla/valhalla"
    package_type = "static-library"
    settings = "os", "arch", "compiler", "build_type"
    default_options = {"boost/*:header_only": True}

    def layout(self):
        cmake_layout(self, src_folder="src")

    def requirements(self):
        self.requires("boost/1.86.0", transitive_headers=True)
        self.requires("protobuf/3.21.12", transitive_headers=True)
        self.requires("zlib/[>=1.2.11 <2]")

    def build_requirements(self):
        if cross_building(self):
            self.tool_requires("protobuf/<host_version>")

    def source(self):
        git = Git(self)
        git.run("init")
        git.run(f"fetch --depth 1 {self.homepage}.git 5c7f918e61306521d79cc4496d40c19c5305fa4b")
        git.run("checkout --detach FETCH_HEAD")
        git.run("submodule update --init --depth 1 --jobs 4 -- "
                "third_party/cpp-statsd-client third_party/date third_party/flatbush "
                "third_party/protozero third_party/rapidjson third_party/tz "
                "third_party/unordered_dense third_party/vtzero")
        # Use Conan's imported ZLIB target instead of the machine's pkg-config path.
        replace_in_file(self, "CMakeLists.txt", "pkg_check_modules(ZLIB REQUIRED IMPORTED_TARGET zlib)",
                        "find_package(ZLIB CONFIG REQUIRED)\nadd_library(PkgConfig::ZLIB ALIAS ZLIB::ZLIB)")

    def generate(self):
        CMakeDeps(self).generate()
        toolchain = CMakeToolchain(self)
        # protoc runs on the build machine, while libprotobuf runs on the target.
        deps = self.dependencies.build if cross_building(self) else self.dependencies.host
        toolchain.variables["Protobuf_PROTOC_EXECUTABLE"] = str(
            Path(deps["protobuf"].package_folder) / "bin" / "protoc"
        )
        toolchain.variables["PROTOBUF_GENERATE_CPP_APPEND_PATH"] = True
        for feature in ("TOOLS", "DATA_TOOLS", "SERVICES", "HTTP", "PYTHON_BINDINGS",
                        "TESTS", "GEOTIFF", "LZ4", "SINGLE_FILES_WERROR"):
            toolchain.variables[f"ENABLE_{feature}"] = False
        toolchain.generate()

    def build(self):
        cmake = CMake(self)
        cmake.configure()
        cmake.build(target="valhalla")

    def package(self):
        CMake(self).install(component="development")
        src = Path(self.source_folder)
        pkg = Path(self.package_folder)
        copy(self, "COPYING", src=src, dst=pkg / "licenses", keep_path=False)
        for dep in ("date", "rapidjson", "unordered_dense", "protozero", "vtzero"):
            copy(self, "*", src=src / "third_party" / dep / "include", dst=pkg / "include")

    def package_info(self):
        self.cpp_info.libs = ["valhalla"]
        self.cpp_info.includedirs = ["include", "include/valhalla"]
        self.cpp_info.defines = ["HAS_REMOTE_API=0", "AUTO_DOWNLOAD=0"]
        if self.settings.os == "iOS":
            self.cpp_info.frameworks = ["Foundation"]
