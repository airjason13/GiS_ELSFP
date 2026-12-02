# GiS_ELSFP

STM32H533RETx / ADuCM451 ELSFP (External Laser Small Form-factor Pluggable) 韌體專案，支援 CMIS 5.4、Zero-Jumper Legacy I2C ⟷ MIPI I3C 雙模動態無縫換軌與非侵入式 Mock 物理模擬。

## I2C ⟷ MIPI I3C 雙模動態換軌與純標準 `ENTDAA` 結論

### 1. 硬體與協定架構
- **共用匯流排**：`PB6 (SCL)` / `PB7 (SDA)` 零跳線動態切換 `GPIO_AF4_I2C1`（400 kHz Open-Drain）與 `GPIO_AF3_I3C1`（3.0 MHz Push-Pull SDR + GPDMA1）。
- **Legacy I2C 模式（開機預設）**：
  - `OA1 = 0x50`：標準 CMIS 5.4 暫存器存取（與 I3C 共用 256-Byte Shadow Memory）。
  - `OA2 = 0x7E`（`I2C_OA2_NOMASK`）：MIPI I3C Broadcast 嗅探。命中時拉起 `s_i3c_snoop_active` **並保持 `RXIE`/`STOPIE` 開啟**即時排空 `RXDR`（防止 `NoStretchMode=DISABLE` 造成 SCL 永久拉低鎖死，且絕不汙染 CMIS Shadow），延後至 `STOPF`（或 `BERR`/`ARLO`）才觸發升軌。
- **MIPI I3C 模式（100% 純標準 `ENTDAA`）**：
  - `bsp_i3c_gpdma_init()` 與 `bsp_i3c_gpdma_reset()` 強制清除 `DEVR0.DAVAL = 0 / DA = 0`（**無任何硬編碼預填位址**），進入標準 `HAL_I3C_STATE_LISTEN`。
  - Host 下發 `ENTDAA` (CCC `0x07`) 仲裁後，於 `I3C_EVR_DAUPDF` ISR 動態鎖存任意合法動態位址（`0x09` / `0x0A` / `0x0B` / `0x12` 等），並原生支援 `SETNEWDA` (CCC `0x88`) 與 `RSTDAA` (CCC `0x06`) 降軌回 I2C。
- **零 50 ms 尾延遲喚醒防線**：
  - 新增專屬事件 `HOST_EVT_MODE_SWITCH (1UL << 8)`，`bsp_mode_switch_request_i2c()` / `request_i3c()` 同時放行 **`osKernelRunning || osKernelLocked`**（避免 FreeRTOS `vTaskSuspendAll()` 期間丟棄通知產生 ~0.1% 50 ms 尾延遲），且於 `HostMgmtTask` 睡眠前加入 `bsp_mode_switch_has_pending()` 二次把關。
  - 切換前執行 `bsp_wait_bus_free()`、在啟用新中斷前清除 pending 旗標，並將切換日誌精簡至 `< 0.9 ms` (`[BUS] I2C` / `[BUS] I3C`)。

### 2. 與 NXP i.MX93 雙端實機聯調驗收結果（2026-12-02）
- **累計穩定度**：連續四輪壓測合計 **8,026 次 I2C ⟷ I3C 模式轉換，0 次總線鎖死、0 次 bit-flip、0 次 CMIS 標頭汙染**，共享總線 IT6263FN HDMI (`0x4c`) 全程共存無干擾。
- **純標準 `ENTDAA` 1,000 輪（2,000 次切換）正式壓測**：
  - 總體成功率：**`2,000 / 2,000`（100.000% PASS）**，耗時 `18.891 s`。
  - **I3C ➔ I2C 降軌**：`avg = 1.194 ms`、`P99 = 1.409 ms`、`max = 2.258 ms`，**100% 單次探測即通**（較舊版 `49.39 ms` 提速約 40 倍）。
  - **I2C ➔ I3C 升軌（含純 `ENTDAA` + `GETPID/BCR/DCR` + `SETNEWDA`）**：`avg = 14.669 ms`（含 10 ms snoop wait，實際硬體切換約 `4.4 ~ 6.2 ms`）。
  - **多動態位址驗證**：`0x0A`、`0x0B`、`0x12` + `SETNEWDA 0x09` 全數 100% PASS。
  - **STM32H533 SWD 計數器交叉稽核**：`s_entdaa_count = 2,026`（精準吻合 1,013 `ENTDAA` + 1,013 `SETNEWDA`）、`s_rstdaa_count = 1,013`（精準吻合 1,013 `RSTDAA`）。

## 韌體併發與資源基線
- **CMIS Shadow 保護**：`cmis_regmap.c` 以 `taskENTER_CRITICAL_FROM_ISR()` / `taskEXIT_CRITICAL_FROM_ISR()` (`BASEPRI` 遮罩優先權 ≥ 5) 保護 ISR/Task 共享記憶體；浮點換算移出臨界區，Page 10h 僅原子寫入 32 Bytes。
- **控制與日誌**：`HostMgmtTask` 對 `TxDisable` 採 level-triggered 獨立處理（先停用後啟用、入隊成功才更新 `s_last_txdis`），`Dispatcher_Process()` 回覆後即刻串接下一筆；全系統統一使用 `debug_printf`（ISR 保護 + 排程啟動前相容）；FreeRTOS Heap 提升至 **32 KB (`32768`)**。
- **CLI 指令手冊**：詳見 [ELSFP_Commands.md](ELSFP_Commands.md)。

## 建置方式
```bash
# Mock 物理模擬版（開發／與 i.MX93 聯調）
cmake -B build -DENABLE_MOCK_SIM=ON
cmake --build build -j4

# Production 硬體版
cmake -B build_prod -DENABLE_MOCK_SIM=OFF
cmake --build build_prod -j4
```

