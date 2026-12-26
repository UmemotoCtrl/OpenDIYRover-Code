# DFR1154 音声単体テスト

実機確認：COM3 で 3200 バイトの read/write が連続して `ESP_OK` を返し、収音ピーク値が変化した。音声内容とスピーカーの可聴再生は未確認。

ESP32-S3 の PDM マイクと外付けスピーカーを使う。マイク収音のピークをログに表示し、約 100 ms をスピーカーに再生する。スピーカーをマイクから離すか音量に注意する（ハウリングに注意）。録音環境によって peak が小さいこともある。

PowerShell でリポジトリルートから実行する。書き込みは現在のファームウェアを上書きする。

```powershell
. .\idf-env.ps1
idf.py -C tests/audio -p COM3 flash monitor
```

`AUDIO init=ESP_OK`、`read=ESP_OK bytes=3200`、`write=ESP_OK bytes=3200` を確認し、マイクの近くで音を出したとき peak が変化すること、スピーカーから再生されることを確認する。`Ctrl+]` でモニター終了。
