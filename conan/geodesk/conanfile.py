from pathlib import Path

from conan import ConanFile
from conan.tools.cmake import CMake, CMakeToolchain, cmake_layout
from conan.tools.files import copy, get


class GeoDeskConan(ConanFile):
    name = "geodesk"
    version = "2.2.1"
    homepage = "https://github.com/clarisma/libgeodesk"
    license = "LGPL-3.0-only", "Apache-2.0"
    package_type = "static-library"
    settings = "os", "arch", "compiler", "build_type"
    exports_sources = "CMakeLists.txt"

    def layout(self):
        cmake_layout(self)

    def source(self):
        get(self, "https://codeload.github.com/clarisma/libgeodesk/tar.gz/73fa4e5ced5a362f23e59443482ac3f21800fca5",
            filename="geodesk.tar.gz",
            sha256="f5d509a6b3d664bcd24c2ce36a752ac42c46ff6335978fd6c1b35d1865edfd47",
            destination="geodesk", strip_root=True)
        get(self, "https://codeload.github.com/greg7mdp/gtl/tar.gz/v1.2.0",
            filename="gtl.tar.gz",
            sha256="1547ab78f62725c380f50972f7a49ffd3671ded17a3cb34305da5c953c6ba8e7",
            destination="gtl", strip_root=True)

    def generate(self):
        CMakeToolchain(self).generate()

    def build(self):
        cmake = CMake(self)
        cmake.configure()
        cmake.build()

    def package(self):
        CMake(self).install()
        src = Path(self.source_folder)
        licenses = Path(self.package_folder) / "licenses"
        for dep in ("geodesk", "gtl"):
            copy(self, "LICENSE", src=src / dep, dst=licenses / dep)
        copy(self, "NOTICE", src=src / "geodesk", dst=licenses / "geodesk")
        copy(self, "*", src=src / "gtl/licenses", dst=licenses / "gtl")

    def package_info(self):
        self.cpp_info.libs = ["geodesk"]
