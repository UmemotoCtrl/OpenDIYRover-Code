# Wi-Fi AP 単体テスト

PowerShell でリポジトリのルートから実行する。書き込みは現在のファームウェアを置き換える。

```powershell
. .\idf-env.ps1
idf.py -C tests/wifi -p COM3 flash monitor
```

ログに `AP OpenDIYRover` と表示され、スマートフォンから SSID `OpenDIYRover`、パスワード `rover-demo-2026` で接続できることを確認する。DHCP のゲートウェイは通常 `192.168.4.1`。この単体テストには HTTP サーバーを含まない。パスワードは開発用の既定値なので、利用時は `idf.py -C tests/wifi menuconfig` の Rover Wi-Fi で変更する。終了は Ctrl+]。

実機結果：COM3 への書き込み後、AP 起動、スマートフォンの接続、DHCP によるアドレス配布を確認。通信中に DELBA / addba 関連ログが繰り返し出ており、通信品質は未確認。
