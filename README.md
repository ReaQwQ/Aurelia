# Aurelia

Dear ImGui ベースの C++20 UI ライブラリです。ウィンドウやコントロールの見た目を変えたり、レイアウトやアニメーションを組んだりできます。

- カスタムウィジェット、テーマ、フォント管理
- Spring / Tween アニメーション、トースト通知
- Flex / Grid、入れ子のレイアウト
- Windows 用の D3D11 背景ブラー（任意）

## 導入

CMake 3.21 以上が必要です。あらかじめ [CPM.cmake](https://github.com/cpm-cmake/CPM.cmake) をプロジェクトに置きます。

```cmake
include(cmake/CPM.cmake)
CPMAddPackage(
    NAME Aurelia
    GITHUB_REPOSITORY ReaQwQ/Aurelia
    GIT_TAG v0.1.0
)
target_link_libraries(MyApp PRIVATE aurelia::aurelia)
```

Aurelia は静的ライブラリです。既定では Dear ImGui v1.92.9b を取得します。アプリがすでに ImGui を使っている場合は、ターゲットを定義してから `set(AURELIA_IMGUI_TARGET my_imgui)` を上の `CPMAddPackage` の前に置きます。依存ライブラリとして追加すると、サンプルとテストは既定で無効です。

## 使用例

既存の ImGui ホストから使う例です。`ui` をフレーム間で保持し、`drawSettings` をホストの `ImGui::NewFrame()` と `ImGui::Render()` の間に呼び出します。

```cpp
#include <aurelia.hpp>

void drawSettings(aurelia::AureliaContext& ui, bool& autosave) {
    auto frame = ui.frame();
    if (auto window = ui.window("Settings", {.bounds = {{40, 40}, {360, 260}}}); window) {
        if (auto panel = ui.panel("Preferences"); panel) {
            ui.checkbox("Autosave", autosave);
        }
    }
}
```

ホストの ImGui コンテキストは `aurelia::AureliaContext ui(ImGui::GetCurrentContext());` で借用できます。UI スレッドで操作し、ホストがコンテキストを破棄する前に `ui.shutdown()` を呼びます。EXE と DLL 間で借用する場合は、同じ ImGui DLL を使います。ビルド設定、CRT、アロケーターと ABI の条件は [組み込みガイド](docs/integration.md#dlls-and-threads) を参照してください。

## サンプル

Windows の MSVC または clang-cl 環境で Win32 / D3D11 サンプルをビルドできます。Visual Studio ジェネレーターでの実行手順です。

```powershell
cmake -S . -B build/demo -DAURELIA_BUILD_EXAMPLE=ON -DAURELIA_BUILD_TESTS=OFF
cmake --build build/demo --config Release
.\build\demo\Release\aurelia_example.exe
```

詳しい使い方は [UI ガイド](docs/guide.md)、[組み込みガイド](docs/integration.md)、[フレームと描画](docs/pipeline.md) にあります。

## ライセンス

Aurelia は [MIT ライセンス](LICENSE) です。Dear ImGui にも [MIT ライセンス](https://github.com/ocornut/imgui/blob/v1.92.9b/LICENSE.txt) が適用されます。サンプルは OS に入っているフォントを使います。
