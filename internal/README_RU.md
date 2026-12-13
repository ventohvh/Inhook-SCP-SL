# INHOOK Internal

Инструкции по сборке, запуску просмотрщика, настройкам и ограничениям находятся в [корневом README](../README.md).

Карта файлов и потоков: [docs/ARCHITECTURE.md](../docs/ARCHITECTURE.md).

- `Build-Portable.ps1` — переносимая сборка LLVM-MinGW.
- `Build.ps1` — Visual Studio 2022 / CMake.
- `src/SelfTest.cpp` — C++-самопроверки, запускаемые через `MenuPreview.exe --self-test`.

Python и отдельные скрипты экспорта для обычной сборки не требуются. Все необходимые ресурсы лежат в `assets/`.
