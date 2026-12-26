# カメラ単体テスト

ローバー本体とは独立した実機テスト。書き込みは実行中のファームウェアを置き換える。

```powershell
. .\idf-env.ps1
idf.py -C tests\camera -p COM3 flash monitor
```

起動後、初期設定の AP `OpenDIYRover`（パスワード `rover-demo-2026`）に接続し、スマートフォンから `http://192.168.4.1/camera.jpg` を開く。JPEG が表示され、繰り返し再読み込みしてもエラーや再起動がないことを確認する。OV3660 と GC2145 の両方を想定し、240×240 RGB565 をソフトウェア JPEG 圧縮する。フレームレート、色、無線負荷は実機測定が必要。GPIO は [DFRobot のサンプル](https://wiki.dfrobot.com/dfr1154/) に基づく。PSRAM 必須。
