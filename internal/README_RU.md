# INHOOK Internal

Инструкции: [корневой README](../README.md).
Карта компонентов: [docs/ARCHITECTURE.md](../docs/ARCHITECTURE.md).

- `Build-Portable.ps1 -Clean -ToolchainBin "C:\Tools\llvm-mingw\bin"` — переносимая сборка.
- `Build.ps1` — Visual Studio 2022 / CMake.
- Готовый файл: `../dist/Inhook-Internal.dll`.
- Промежуточные файлы: `../.build/`.

Меню работает внутри игры. EXE-просмотрщика и Python-скриптов нет.
