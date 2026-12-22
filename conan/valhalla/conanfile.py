from pathlib import Path

from conan import ConanFile
from conan.tools.build import cross_building
from conan.tools.cmake import CMake, CMakeDeps, CMakeToolchain, cmake_layout
from conan.tools.files import copy, get, replace_in_file, save
from conan.tools.scm import Git


class ValhallaConan(ConanFile):
    name = "valhalla"
    version = "3.9.3"
    license = "MIT"
    homepage = "https://github.com/valhalla/valhalla"
    exports = "walking.patch", "walking.cmake"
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
        git.run(f'apply "{self.recipe_folder}/walking.patch"')
        # Define the generated Lua header in the same directory as the valhalla target.
        copy(self, "walking.cmake", src=self.recipe_folder, dst=Path(self.source_folder) / "src")
        save(self, "src/CMakeLists.txt", '\ninclude("${CMAKE_CURRENT_SOURCE_DIR}/walking.cmake")\n', append=True)
        get(self, "https://www.lua.org/ftp/lua-5.4.7.tar.gz",
            sha256="9fbf5e28ef86c69858f6d3d34eccc32e911c1a28b4120ff3e84aaa70cfbf1e30",
            destination="third_party/lua", strip_root=True)
        get(self, "https://codeload.github.com/osmcode/libosmium/tar.gz/3ba18aed2c90e6869d0a85341a2ee0d406bfe8c2",
            filename="libosmium.tar.gz",
            sha256="cdac950270285ce4671450bb80050beab4cef1717e55a0aad335b254109f4a34",
            destination="third_party/libosmium", strip_root=True)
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
        copy(self, "LICENSE", src=src / "third_party/libosmium", dst=pkg / "licenses/libosmium")
        copy(self, "readme.html", src=src / "third_party/lua/doc", dst=pkg / "licenses/lua")
        copy(self, "util.h", src=src / "valhalla/mjolnir", dst=pkg / "include/valhalla/mjolnir")
        for dep in ("libosmium", "date", "rapidjson", "unordered_dense", "protozero", "vtzero"):
            copy(self, "*", src=src / "third_party" / dep / "include", dst=pkg / "include")

    def package_info(self):
        self.cpp_info.libs = ["valhalla"]
        self.cpp_info.includedirs = ["include", "include/valhalla"]
        self.cpp_info.defines = ["HAS_REMOTE_API=0", "AUTO_DOWNLOAD=0"]
        if self.settings.os == "iOS":
            self.cpp_info.frameworks = ["Foundation"]
