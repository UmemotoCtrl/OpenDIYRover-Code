# カメラ単体テスト

ローバー本体とは独立した実機テスト。書き込みは実行中のファームウェアを置き換える。

```powershell
. .\idf-env.ps1
idf.py -C tests\camera -p COM3 flash monitor
```

起動後、初期設定の AP `OpenDIYRover`（パスワード `rover-demo-2026`）に接続し、スマートフォンから `http://192.168.4.1/camera.jpg` を開く。JPEG が表示され、繰り返し再読み込みしてもエラーや再起動がないことを確認する。GC2145 を対象に、GPIO 5 の XCLK を 10 MHz とし、240×240 RGB565 をソフトウェアで JPEG 圧縮する。ESP-IDF 6.0.3 と esp32-camera 2.2.0 の実機試験では単体・統合ファームウェアとも HTTP 経由で 10 回連続取得できた。長時間の安定性は未確認。GPIO は [DFRobot のサンプル](https://wiki.dfrobot.com/dfr1154/) に基づく。PSRAM 必須。
