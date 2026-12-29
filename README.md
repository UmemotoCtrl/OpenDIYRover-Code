# Open DIY Rover

機械CADは別repoで公開 ([UmemotoCtrl/OpenDIYRover-Mech-CAD](https://github.com/UmemotoCtrl/OpenDIYRover-Mech-CAD))。本repoではそのファームウェアを公開します。配線は無計画。

DFRobot DFR1154（ESP32-S3）を使った、スマートフォンのブラウザから操作する屋内向けクローラーローバー。ESP-IDF で開発しており、Wi-Fi アクセスポイント、左右の走行操作、カメラ画像、音声を統合するファームウェアを実装している。

## 操作画面

縦画面ではスライドパッド、横画面では左右のスライダーで操作する。以下のカメラ映像はイメージです。

| 縦画面 | 横画面 |
| --- | --- |
| ![縦画面の操作例](docs/images/portrait-example.png) | ![横画面の操作例](docs/images/landscape-example.png) |

## 現在の状態

実機で Wi-Fi AP へのスマートフォン接続、操作画面の表示、左右の前進方向と指を離した際の停止、音声単体テストの試験音を確認した。カメラは ESP-IDF 6.0.3 で単体・統合ファームウェアから JPEG を各 10 回連続取得できた。

ユーザーによると、ESP-IDF v5.5 と v6.0 の共存環境でビルドしたファームウェアでは全機能が動作していた。環境整理後のファームウェアでも、PC から現行の QVGA 設定で JPEG を 10 回連続取得・復号し、320×240 と確認した。ローバーからスマートフォン、スマートフォンからローバーへの音声と走行は、ユーザーが動作を確認済み。走行速度はやや遅めとのこと。長時間安定性は未確認。

環境名を整理した後、既存の `firmware/sdkconfig` を使って再ビルドし、実機に書き込み済み。アプリ領域の空きは約 1%。PC から操作画面と音声データの応答を確認し、状態 API はサーボ・カメラ・音声すべて使用可能と返した。バッテリー未接続時にはサーボ確認がタイムアウトした。経緯と対処は [開発ノート](DEVELOPMENT_NOTES.md) を参照。

## ハードウェア

- DFRobot DFR1154：ESP32-S3、GC2145 カメラ、マイク、スピーカー用アンプ。スピーカーは別途接続する。
- FEETECH STS3215-C018 × 2：左右クローラー駆動。左 ID 2、右 ID 1、連続回転用モード 1 を設定済み。
- Waveshare Bus Servo Adapter (A)：DFR1154 の UART とサーボバスを接続する。

C018 の電源仕様は未確認のため、対応する仕様書と手元の個体を確認する。配線前にサーボ電源、アダプタのジャンパ、UART の信号電圧、共通 GND を確認する。GPIO43 / 44 をサーボ UART に使い、コンソールは USB Serial/JTAG を使う。走行試験は車体を浮かせて低速で行う。

## 実装

- **操作画面**：縦画面のスライドパッド、横画面の左右スライダー、カメラ画像、音声操作、モータ再接続、赤外線ライト操作を実装。
- **走行**：HTTP で左右の速度を受信。指を離すとスライダーをゼロに戻し、ローバー側に 400 ms のウォッチドッグと Wi-Fi 切断時の停止処理を設けている。停止指令がサーボに届くことを含め、統合状態での通信断停止は実機検証が必要。
- **カメラ**：GC2145 の RGB565 フレームを PSRAM に取得し、JPEG に変換して HTTP で返す。画面は静止画を繰り返し取得する。
- **音声**：ローバー側マイクの音声受信と、スマートフォン側マイクからローバーのスピーカーへの送信を実装。ブラウザのマイクには通常 HTTPS などの secure context が必要。

**使用上の注意：** 停止 API はサーボへの停止指令が失敗しても成功を返すため、応答だけでは停止を確認できない。車体を浮かせて試験し、異常時は電源を切れる状態で使用する。操作 API には追加認証やオリジン検証がなく、AP に接続できる相手が操作できる。また、マイク音声 API は別オリジンからの読み取りを許可しているため、AP 接続中に開いた Web ページなどから音声を取得されるおそれがある。信頼できる端末とネットワーク環境で使用する。

## 開発・実行

確認済みの開発環境は Windows、PowerShell、ESP-IDF v6.0.3、uv で作成した Python 3.11 仮想環境。セットアップの詳細は [環境メモ](ENVIRONMENT.md) を参照。

リポジトリのルートから環境を初期化し、統合ファームウェアをビルドする。

```powershell
Copy-Item .env.example .env
# .env を開き、ROVER_WIFI_PASSWORD に個別の英数字 8〜63 文字を設定する
. .\idf-env.ps1
idf.py -C firmware -B build\firmware build
```

実機に書き込む場合は、接続先ポートを確認してから次を実行する。書き込みは基板内のファームウェアを上書きする。

```powershell
idf.py -C firmware -B build\firmware -p COM3 flash monitor
```

スマートフォンを AP `OpenDIYRover` に `.env` で設定したパスワードで接続し、ブラウザで `http://192.168.4.1/` を開く。SSID は `idf.py -C firmware menuconfig` の Rover Wi-Fi で変更できる。パスワードの変更後は再ビルド・書き込みが必要。`.env` は Git 管理外だが、パスワードはビルド生成物とファームウェアに含まれるため公開しない。AP 接続後の操作 API に追加認証はない。モニター終了は `Ctrl+]`。

スマートフォンでは、モバイル回線をオフにしてブラウザのプライベートモードを使うと、操作画面を安定して表示できた。それ以外では検索画面に飛ばされることが多く、キャッシュを削除しても安定しなかった。

### Chrome でスマートフォンのマイクを使う

HTTP ではマイクを利用できないため、対応する Chrome で次の開発用設定を行う。

1. `chrome://flags/#unsafely-treat-insecure-origin-as-secure` を開く。
2. `Insecure origins treated as secure` に `http://192.168.4.1` を入力し、`Enabled` にして Chrome を再起動する。
3. 操作画面を開き、マイクの使用を許可する。

これは指定した HTTP アドレスを安全なオリジンとして扱う設定で、通信を暗号化するものではない。使い終えたら設定を戻す。Chrome のバージョンや端末によって設定を利用できない場合がある。[Chromium の説明](https://www.chromium.org/Home/chromium-security/deprecating-powerful-features-on-insecure-origins/)

## リポジトリ構成

- [firmware](firmware/)：統合ファームウェアとブラウザ操作画面。
- [components](components/)：カメラ、音声、サーボ、Wi-Fi の各コンポーネント。
- [サーボ単体テスト](examples/servo_test/README.md)、[カメラ単体テスト](tests/camera/README.md)、[音声単体テスト](tests/audio/README.md)、[Wi-Fi 単体テスト](tests/wifi/README.md)：各機能の試験手順。
- [開発ノート](DEVELOPMENT_NOTES.md)：実機試験で困った点、対処、未確認事項。

## 参考資料

- [DFR1154 製品資料・サンプル](https://wiki.dfrobot.com/dfr1154/)
- [ESP-IDF コマンドラインツール](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/api-guides/tools/idf-py.html)
- [Waveshare Bus Servo Adapter (A)](https://docs.waveshare.com/Bus_Servo_Adapter_A)
- [MDN: getUserMedia と secure context](https://developer.mozilla.org/en-US/docs/Web/API/MediaDevices/getUserMedia)

## ライセンス

[MIT License](LICENSE)。依存ライブラリにはそれぞれのライセンスが適用される。
