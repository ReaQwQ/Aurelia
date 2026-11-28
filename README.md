# Aurelia

Dear ImGui ベースの C++20 UI ライブラリです。ウィンドウやコントロールの見た目を変えたり、レイアウトやアニメーションを組んだりできます。

- カスタムウィジェット、テーマ、フォント管理
- Spring / Tween アニメーション、トースト通知
- Flex / Grid、入れ子のレイアウト
- アプリウィンドウ、DockSpace、入れ子の ScrollArea
- LunaSVG を使った静的 SVG アイコン、ロゴ、画像の描画
- Windows 用の D3D11 背景ブラー

## 導入

次の CPM 例は公開済みの v0.3.0 を取得します。手元の v0.4 開発版は `add_subdirectory` または CPM の `SOURCE_DIR` で指定します。

CMake 3.21 以上が必要です。あらかじめ [CPM.cmake](https://github.com/cpm-cmake/CPM.cmake) をプロジェクトに置きます。

```cmake
include(cmake/CPM.cmake)
CPMAddPackage(
    NAME Aurelia
    GITHUB_REPOSITORY ReaQwQ/Aurelia
    VERSION 0.3.0
    GIT_TAG v0.3.0
)
target_link_libraries(MyApp PRIVATE aurelia::aurelia)
```

FetchContent、add_subdirectory、インストール済みパッケージの find_package にも対応しています。[組み込みガイド](docs/integration.md) · [v0.2.0 からの移行](docs/migration-0.3.md)

Aurelia は静的ライブラリです。既定では Dear ImGui v1.92.9b を取得します。アプリがすでに ImGui を使っている場合は、ターゲットを定義してから `set(AURELIA_IMGUI_TARGET my_imgui)` を上の `CPMAddPackage` の前に置きます。依存ライブラリとして追加すると、サンプルとテストは既定で無効です。

## 使用例

以下は v0.4 の名前空間を使用します。

既存の ImGui ホストから使う例です。`ui` をフレーム間で保持し、`drawSettings` をホストの `ImGui::NewFrame()` と `ImGui::Render()` の間に呼び出します。

```cpp
#include <aurelia.hpp>

void drawSettings(Aurelia::Context& ui, bool& autosave) {
    auto frame = ui.frame();
    if (auto window = ui.window("Settings", {.bounds = {{40, 40}, {360, 260}}}); window) {
        if (auto panel = ui.panel("Preferences"); panel) {
            ui.checkbox("Autosave", autosave);
        }
    }
}
```

ホストの ImGui コンテキストは `aurelia::AureliaContext ui(ImGui::GetCurrentContext());` で借用できます。UI スレッドで操作し、ホストがコンテキストを破棄する前に `ui.shutdown()` を呼びます。EXE と DLL 間で借用する場合は、同じ ImGui DLL を使います。ビルド設定、CRT、アロケーターと ABI の条件は [組み込みガイド](docs/integration.md#dlls-and-threads) を参照してください。

フレーム内で `appWindow` を使うと、タイトルバーから移動でき、辺や隅でサイズ変更できるウィンドウを作れます。

```cpp
ui.appWindow("Settings", {.id="settings", .size={640,480}, .minSize={320,240}}, [&] {
    ui.scrollArea("Preferences", [&] {
        ui.checkbox("Autosave", autosave);
    });
});
```

`AURELIA_IMGUI_DOCKING=ON` でビルドし、所有コンテキストでフレーム開始前に `ui.setWorkspaceFeatures({.docking=true})` を呼ぶと、`ui.dockSpace("Workspace", body)` 内のアプリウィンドウをドッキングできます。CPM では `OPTIONS "AURELIA_IMGUI_DOCKING ON"` を指定できます。借用コンテキストのフラグ、初期レイアウト、保存・復元は [アプリウィンドウの利用例](docs/next-api.md#application-windows-and-scrolling) を参照してください。

```cpp
// Call during an Aurelia frame with docking enabled by the host.
ui.dockSpace("Workspace", [&] {
    ui.appWindow("Settings", [&] { ui.text("Application settings"); });
});
```

SVG は標準搭載です。読み込んだ SVG は Aurelia::SvgHandle として再利用でき、単色アイコンの色は描画時に指定できます。詳しくは [SVG ガイド](docs/svg.md) を参照してください。

SVG の入力には信頼済みのアセットを使用してください。ホストは描画データの消費または破棄を済ませてから `ui.svg().finishFrame()` を呼びます。Aurelia を更新する際は、Aurelia の型を共有する EXE と DLL をまとめて再ビルドしてください。


## サンプル

Windows の開発者シェルで `just demo` を実行すると Win32 / D3D11 デモをビルドでき、`just run-demo` で起動できます。通常版は `just debug` または `just release`、Docking 版は `just docking`、テストは `just test` または `just test-docking` です。CMake プリセットとローカル設定の分離方法は [組み込みガイド](docs/integration.md#local-development) にあります。

SVG を有効にしたサンプルを `--svg-gallery` 付きで起動すると、暗色・明色背景でアイコン、ロゴ、グラデーション、ボタンを比較できます。

サンプルの **Docking Workspace** ページは `--workspace` でも起動できます。Docking 版では Explorer、Preview、Properties、Console の初期配置を変更し、保存、復元、リセットができます。Preview の入れ子スクロールと Console の 10,000 行も試せます。

詳しい使い方は [UI ガイド](docs/guide.md)、[組み込みガイド](docs/integration.md)、[フレームと描画](docs/pipeline.md) にあります。

## ライセンス

Aurelia は [MIT ライセンス](LICENSE) です。Dear ImGui にも [MIT ライセンス](https://github.com/ocornut/imgui/blob/v1.92.9b/LICENSE.txt) が適用されます。サンプルは OS に入っているフォントを使います。

## v0.4 の API と Example

- [移行ガイド](docs/migration-0.4.md) に名前空間、ヘッダー、CMake、D3D11 シェーダーの変更をまとめています。
- [生産性 API](docs/productivity.md) では仮想リスト・グリッド・テーブル、コマンド、履歴、Markdown、Inspector を扱います。
- Example の Large Data では100万件のデータを表示します。Productivity では編集の取り消し、Ctrl+K、ドラッグ＆ドロップ、Markdown、Inspector を試せます。
