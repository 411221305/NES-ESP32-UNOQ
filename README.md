# NES-ESP32-UNOQ

以 NodeMCU-32S 執行 Nofrendo NES 模擬器，搭配 MAR2201 ILI9225 SPI 螢幕、無源蜂鳴器，以及 Arduino UNO Q 提供的手機網頁手把。

## 系統架構

```text
手機瀏覽器
    │ Wi-Fi / HTTP :8080
    ▼
Arduino UNO Q Linux
    │ RouterBridge + UART
    ▼
NodeMCU-32S ESP32
    ├─ Nofrendo NES emulator
    ├─ MAR2201 ILI9225 display
    └─ passive buzzers
```

公開版預設使用 `Chase` 測試 ROM。馬力歐 ROM 不包含在 repository 中；若要執行自己合法取得的 ROM，請自行放入專案並依照程式中的 ROM 設定修改。

## 目錄

- `esp32/NES_ESP32/`：ESP32 模擬器、顯示器、聲音與 UART 輸入
- `uno-q/NES_button_UART/`：UNO Q RouterBridge 到 ESP32 UART 的橋接程式
- `controller/phone_controller.py`：手機橫向網頁手把
- `docs/wiring.md`：接線與啟動步驟

## 需要安裝的元件

### Arduino IDE

- ESP32 board package（NodeMCU-32S 使用一般 ESP32 Dev Module 設定）
- Arduino GFX Library
- arduino-nofrendo
- Arduino UNO Q board package
- Arduino_RouterBridge library

### UNO Q Linux

```bash
sudo apt install -y python3-msgpack
```

## 建置順序

1. 將 `uno-q/NES_button_UART/NES_button_UART.ino` 上傳到 UNO Q。
2. 將 `esp32/NES_ESP32/NES_ESP32.ino` 上傳到 NodeMCU-32S。
3. 透過 SSH 登入 UNO Q，啟動手機控制器：

   ```bash
   python3 /home/arduino/phone_controller.py
   ```

4. 手機連到與 UNO Q 相同的 Wi-Fi，開啟：

   ```text
   http://<UNO_Q的區域網路IP>:8080/
   ```

## 授權與 ROM

本 repository 沒有宣告額外的開源授權。Nofrendo 與其他第三方函式庫請依各自原始 repository 的授權條款使用。

本專案不散布商業 NES 遊戲 ROM。請只使用自己合法取得、且有權在裝置上使用的 ROM 檔案。
