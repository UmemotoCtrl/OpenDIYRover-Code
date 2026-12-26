# カメラ単体テスト

ローバー本体とは独立した実機テスト。書き込みは実行中のファームウェアを置き換える。

```powershell
. .\idf-env.ps1
idf.py -C tests\camera -p COM3 flash monitor
```

起動後、初期設定の AP `OpenDIYRover`（パスワード `rover-demo-2026`）に接続し、スマートフォンから `http://192.168.4.1/camera.jpg` を開く。JPEG が表示され、繰り返し再読み込みしてもエラーや再起動がないことを確認する。GC2145 を対象に、GPIO 5 の XCLK を 10 MHz とし、RGB565 をソフトウェアで JPEG 圧縮する。過去の単体・統合試験ではそれぞれ 240×240 の画像を HTTP 経由で 10 回連続取得できた。その後の現行 QVGA 設定では、環境整理後の統合ファームウェアから PC 経由で 320×240 の JPEG を 10 回連続取得・復号した。長時間の安定性は未確認。GPIO は [DFRobot のサンプル](https://wiki.dfrobot.com/dfr1154/) に基づく。PSRAM 必須。詳細は [開発ノート](../../DEVELOPMENT_NOTES.md) を参照。
