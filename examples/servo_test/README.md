# STS3215 サーボ単体テスト

ESP32-S3 の TX GPIO43、RX GPIO44 を Waveshare Bus Servo Adapter (A) へ接続する。アダプタの UART 接続はメーカー指定の TX–TX、RX–RX、GND 共通、ジャンパ A。サーボ電源・信号電圧を確認し、車輪を浮かせて行う。実機の ID、ボーレート、向きが初期値 左 2・右 1、1 Mbps、正方向と異なる場合は `main/main.c` を修正する。USB Serial/JTAG をコンソールに使い GPIO43/44 と衝突させない。

実機構成は左 ID 2、右 ID 1、両方モード 1。モードの読み取りと左右の低速駆動、停止、左の 400 ms 通信タイムアウト停止を確認済み（動作・停止は使用者が目視）。前進方向の左右の整合は未確認。

PowerShell でリポジトリルートから：

```powershell
. .\idf-env.ps1
idf.py -C examples\servo_test -p COM3 flash monitor
```

コンソールで各文字を送信後 Enter：

- `p`：ID 1、2 のモード読み出しと検証。両方とも mode=1 で成功。
- `ID1TO2`：**バスに変更対象のサーボを物理的に1台だけ接続した状態でのみ実行。** ID 1 のサーボを ID 2 に変更し EEPROM に保存する。対象の ID 読み出し、変更先 ID の無応答、変更後の ID 読み出しを確認する。変更先の無応答は、同一 ID のサーボが2台つながっていないことの証明にはならない。2台を同時接続したまま実行すると両方の ID が変わる可能性がある。失敗時は ID 1・2 をそれぞれ確認し、電源や配線を点検する。
- `1` または `2`：指定サーボを連続回転用モード 1 に変更。**EEPROM に保存され、電源断後も維持される。** 値が既に 1 なら書き換えない。`p` で確認する。
- `l` / `r`：対応側を 150 steps/s で 200 ms 程度回し停止する。
- `w`：左に指令し、停止指令を送らず 400 ms のウォッチドッグで停止することを目視確認。
- `s`：停止指令。

戻り値 OK は UART 送信の成功であり、動作・停止の確認ではない。バスの断線やサーボ側の故障時は停止命令が届かない。読み出しが失敗する場合は ID 重複、電源、配線、ジャンパ、ボーレートを点検する。ソース：[FEETECH 仕様書](https://evelta.com/content/datasheets/501-STS3215-C044.pdf)、[Waveshare 配線](https://docs.waveshare.com/Bus_Servo_Adapter_A/Product-Wiring-Example)、[STS レジスタとコマンド例](https://github.com/orcahand/orca_core/blob/main/orca_core/hardware/feetech/sms_sts.py)。
