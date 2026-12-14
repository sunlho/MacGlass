[settings]
os=Windows
arch=x86_64
build_type=Release
compiler=gcc
compiler.version=15
compiler.cppstd=20
compiler.libcxx=libstdc++11

[conf]
tools.cmake.cmaketoolchain:generator=Ninja
tools.build:compiler_executables={"c": "D:/Qt/Tools/mingw1510_64/bin/gcc.exe", "cpp": "D:/Qt/Tools/mingw1510_64/bin/g++.exe"}
tools.env.virtualenv:powershell=True

[buildenv]
PATH=+(path)D:/Qt/Tools/mingw1510_64/bin
PATH=+(path)D:/Qt/Tools/Ninja
