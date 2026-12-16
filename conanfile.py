from conan import ConanFile
from conan.tools.cmake import CMakeDeps, CMakeToolchain, cmake_layout


class MacGlassConan(ConanFile):
    name = "macglass"
    version = "1.5.0"
    package_type = "application"
    settings = "os", "compiler", "build_type", "arch"
    default_options = {
        "spdlog/*:header_only": True,
        "spdlog/*:use_std_fmt": True,
    }

    def requirements(self):
        # 轻量级第三方 C++ 库由 Conan 2 管理；Qt 6 本体使用 D:/Qt/6.12.1/mingw_64 预编译包
        self.requires("nlohmann_json/3.11.3")
        self.requires("spdlog/1.14.1")

    def layout(self):
        cmake_layout(self, build_folder="build-qt")

    def generate(self):
        deps = CMakeDeps(self)
        deps.generate()

        tc = CMakeToolchain(self)
        tc.user_presets_path = False
        tc.generate()
