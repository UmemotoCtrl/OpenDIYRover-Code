# 開発環境メモ

## 現在の環境

- OS・シェル：Windows、PowerShell
- 対象：DFRobot DFR1154（ESP32-S3）
- シリアルポート：`COM3`（ポートの存在を確認。接続機器の識別は未実施）
- ESP-IDF：v6.0.3、リポジトリ内の `esp-idf/`。実機での確認状況は [README](README.md) を参照。
- Python：uv で作成した Python 3.11 の `.idf-venv/`。依存関係も uv で導入。
- ESP-IDF のツール：`C:\rover-idf-tools`。リポジトリ内の SDK と仮想環境は Git 管理対象外。
- 旧環境の ESP-IDF v5.5.3 で ESP32-S3 向け公式 `hello_world` のビルド、COM3 への書き込みと起動を確認済み。シリアルログに `Hello world!` とカウントダウンが表示され、再起動した。
- チップは ESP32-S3 revision v0.2、内蔵 PSRAM 8 MB と認識。物理フラッシュは 16 MB と検出されたが、サンプルの設定は 2 MB のため 2 MB として動作する。本番設定では 16 MB を指定して確認する。
- サンプル起動ログは GPIO43・44 をコンソール UART と表示する。サーボ通信用に使用する際はコンソール設定との競合を解消する。

## 初回セットアップ

Windows、PowerShell、Git、[uv](https://docs.astral.sh/uv/) を用意し、リポジトリのルートで次を実行する。SDK とツールの取得にはネットワーク接続と十分な空き容量が必要。

```powershell
git clone --branch v6.0.3 --depth 1 --recursive --shallow-submodules https://github.com/espressif/esp-idf.git esp-idf
uv venv --python 3.11 .idf-venv
$env:IDF_TOOLS_PATH = 'C:\rover-idf-tools'
New-Item -ItemType Directory -Force $env:IDF_TOOLS_PATH | Out-Null
Invoke-WebRequest https://dl.espressif.com/dl/esp-idf/espidf.constraints.v6.0.txt -OutFile "$env:IDF_TOOLS_PATH\espidf.constraints.v6.0.txt"
uv pip install --python .idf-venv/Scripts/python.exe --constraint "$env:IDF_TOOLS_PATH\espidf.constraints.v6.0.txt" --requirement esp-idf/tools/requirements/requirements.core.txt
.\.idf-venv\Scripts\python.exe .\esp-idf\tools\idf_tools.py --idf-path (Join-Path (Get-Location) 'esp-idf') install --targets=esp32s3
```

`C:\rover-idf-tools` は Windows のパス長制限を避けるための短いパス。フォルダーを作成できない環境では、短く書き込み可能なパスに変更し、`idf-env.ps1` の `IDF_TOOLS_PATH` も同じ値にする。

## 環境の初期化

プロジェクトのルートから PowerShell で実行する。

```powershell
. .\idf-env.ps1
idf.py --version
```

新しい PowerShell を開いたときは毎回初期化する。`idf-env.ps1` はローカルのツールと仮想環境を設定し、ESP-IDF の環境を読み込む。Python パッケージが必要になった場合は uv を使う。

## 最初のサンプル

ESP-IDF 付属の `hello_world` は、USB 書き込みと起動ログの確認に適した最小限の例。カメラ・マイク・LED は使用しない。出力後にカウントダウンして再起動を繰り返す。

プロジェクトのルートから実行する例：

```powershell
. .\idf-env.ps1
idf.py -C esp-idf\examples\get-started\hello_world -B "$env:TEMP\rover-idf-hello-build" -p COM3 flash monitor
```

書き込みは基板上の既存ファームウェアを上書きする。必要な場合は先に保存する。ログが表示されない場合は USB 接続・ポートを確認し、RST を試す。書き込みモードに入れない場合、メーカーの手順では BOOT を押しながら RST を押す。モニターの終了は `Ctrl+]`。

この汎用サンプルの成功は DFR1154 固有のカメラや音声が動作することを意味しない。DFRobot の [USB Web カメラの ESP-IDF サンプル](https://wiki.dfrobot.com/dfr1154/docs/21375) は、次にカメラを調べる候補。

## 記録・運用

- 基板リビジョン、使用ピン、サーボ ID・方向、電源仕様、実機テスト結果を確認後に追記する。
- プロジェクトのソース、`CMakeLists.txt`、依存定義、必要な `sdkconfig.defaults` を Git 管理する。
- `idf.py set-target` は設定を再生成するため、既存プロジェクトでは影響を確認してから実行する。
- 他の環境へ再構築する際は、ESP-IDF v6.0.3 と ESP32-S3 向けツールを導入し、uv で仮想環境と ESP-IDF の制約ファイルに従った依存関係を用意する。[公式 Windows 手順](https://docs.espressif.com/projects/esp-idf/en/v6.0.3/esp32s3/get-started/windows-setup-update.html) は参考になるが、標準インストールスクリプトは Python パッケージ導入に pip を使用する。
