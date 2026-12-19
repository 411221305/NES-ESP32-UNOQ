# 接線

## MAR2201 到 NodeMCU-32S

| MAR2201 | NodeMCU-32S |
|---|---|
| VCC | 3.3V |
| GND | GND |
| LED | 3.3V |
| CLK | GPIO18 / VSPI SCK |
| SDI | GPIO23 / VSPI MOSI |
| RS/DC | GPIO21 |
| RST | GPIO22 |
| CS | GPIO27 |

## 無源蜂鳴器

| 元件 | NodeMCU-32S |
|---|---|
| 蜂鳴器 1 正極 | GPIO25 |
| 蜂鳴器 2 正極 | GPIO26 |
| 兩個蜂鳴器負極 | GND |

每個蜂鳴器串聯約 100–220 Ω 電阻會比較保護 GPIO；若手邊沒有電阻，請避免長時間以最大音量驅動。

## UNO Q 到 ESP32

| Arduino UNO Q | NodeMCU-32S |
|---|---|
| D1 / TX | GPIO16 / RX2 |
| GND | GND |

UNO Q 的 UART 封包格式為：

```text
0xA5 0x5A button_mask_low button_mask_high checksum
```

## 手機控制器

在 UNO Q Linux 執行：

```bash
python3 /home/arduino/phone_controller.py
```

手機連到同一個區域網路後，開啟：

```text
http://<UNO_Q的區域網路IP>:8080/
```

例如 UNO Q 的 Wi-Fi 位址是 `192.168.1.153` 時：

```text
http://192.168.1.153:8080/
```
