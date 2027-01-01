# ビルド方法（Windows x64）

このリポジトリは実行ファイルに対応する改変済みソースを収録しています。BYODおよび依存ライブラリの固定版、必要なリソース、GuitarMLのモデル、ASIO共通ヘッダーを含み、元の個人環境の設定・保存音色・録音は不要です。JUCEの不要なサンプルアプリ・未使用デモ素材は除いています。

## 必要なもの
- Windows 10/11 64-bit、Visual Studio 2022 C++ビルドツールとWindows SDK
- CMake、Ninja、clang-cl（C++20）

Visual Studioの「x64 Native Tools Command Prompt」で実行:
```powershell
cmake -S . -B build -G Ninja -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl -DCMAKE_BUILD_TYPE=Release -DBYOD_BUILD_CLAP=OFF -DBYOD_BUILD_PRESET_SERVER=OFF -DBYOD_BUILD_ADD_ON_MODULES=OFF -DCHOWDSP_ENABLE_OPENGL=OFF -DTONE_LAB_ENABLE_EXTERNAL_VST3=OFF -DTONE_LAB_ISOLATED_STANDALONE_OUTPUT=ON "-DASIOSDK_DIR=$PWD/third_party/asio-sdk"
cmake --build build --parallel 4 --target BYOD_Standalone BYOD_headless
```
生成物: `build/candidate-standalone/Guitar Tone Lab.exe`。システム音声・各メーカーのASIOドライバは同梱しません。詳しいライセンスは NOTICE.md と各依存ライブラリのライセンスを確認してください。

この公開版は、ビルドPC名を記録しない公開用ソースからRelease構成でビルドします。コンパイラ、SDK、実行環境によってバイナリハッシュが異なることがあります。ヘッドレスの日本語表示検査用文字列のみ公開用に一般化（製品コードには影響しません）。

