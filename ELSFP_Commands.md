# ELSFP 支援指令

`<lane>` 可填 `1`～`8` 或 `all`。雷射指令必須明確指定 Lane。

## 基本與系統指令

| 指令 | 用途 |
| --- | --- |
| `help` | 列出指令分類 |
| `help get` / `help set` | 列出查詢／設定對象 |
| `help get system` / `elsfp` / `msm` / `laser` | 顯示對應模組指令用法 |
| `get system status` | 查詢所有 Task 工作狀態與 Stack 最低剩餘空間 |
| `get system version` | 顯示韌體版本、Build ID、建置時間與目前執行 Bank |
| `get clock status` | 顯示 SYSCLK / HCLK / PCLK1~3 時脈頻率（250 MHz） |
| `get bank status` | 查詢 STM32H533 Dual-Bank Flash 作用中與備援 Bank |
| `set bank swap` / `flash bank swap` | 切換 `FLASH_OPTSR_SWAP_BANK` 並觸發硬體重啟換軌 |

## 匯流排與 CMIS 5.4 診斷指令

| 指令 | 用途 |
| --- | --- |
| `get i3c status` | 顯示目前 PB6/PB7 實體模式（I3C1 / I2C1）、動態地址與統計 |
| `set bus mode <i3c\|i2c>` | 即時切換 PB6/PB7 硬體匯流排模式（經 `HOST_EVT_MODE_SWITCH` 喚醒） |
| `get cmis telemetry` | 顯示 CMIS 5.4 即時溫度、電壓、狀態與 8-Lane 遙測表 |
| `get cmis page <0\|00\|01\|02\|10\|9f\|all>` | 傾印指定 128B CMIS 分頁或 256B Active Shadow Window |

## ELSFP / MSM / Laser 控制指令

| 指令 | 用途 |
| --- | --- |
| `get elsfp status` | 查詢模組、全部 8 Lane 雷射、TEC 及故障資料 |
| `get msm status` | 查詢 MSM 狀態、廣播序號及電源模式 |
| `get msm reset` | 查詢目前軟體 Reset 請求 |
| `get msm lowpower` | 查詢目前 Host LowPwrS 訊號 |
| `get msm fault` | 查詢目前 Safety fault 訊號 |
| `set msm reset <0或1>` | 設定／解除軟體 Reset 請求 |
| `set msm lowpower <0或1>` | 1 要求低功耗；0 要求升功耗 |
| `set msm fault <0或1>` | 設定／解除模擬 Fault 輸入，不清除 Safety 的故障鎖存 |
| `get laser <lane> status` | 查詢指定 Lane 的要求設定、實際狀態與量測資料 |
| `get tec temperature <1或2>` | 查詢指定 TEC 溫度量測值，單位 mdegC |
| `get tec current <1或2>` | 查詢指定 TEC 電流量測值，單位 mA |
| `get module temperature` | 查詢模組本體溫度量測值，單位 mdegC |
| `get ddm status` | 查詢 DDM 的 Warning 與 Alarm bit map |
| `set tec temperature <1或2> <mdegC>` | 發布指定 TEC 的溫度量測值，例如 `set tec temperature 1 80000` |
| `set tec current <1或2> <mA>` | 發布指定 TEC 的電流量測值 |
| `set module temperature <mdegC>` | 發布模組本體溫度量測值 |
| `set laser <lane> enable <0或1>` | 設定停用／啟用要求 |
| `set laser <lane> bias <uA>` | 設定偏壓電流要求，單位 µA |
| `set laser <lane> power <uW>` | 設定光功率目標，單位 µW |
| `set laser <lane> apc <0或1>` | 設定 APC 停用／啟用要求 |
## Mock 物理模擬與故障注入指令（需 `ENABLE_MOCK_SIM=ON`）

| 指令 | 用途 |
| --- | --- |
| `get mock status` | 查詢 Mock 物理模擬狀態、點亮通道數與注入故障旗標 |
| `set mock temp <mdegC>` | 注入強制 TEC 溫度（例如 `55000` = 55.0 °C，`0` 清除恢復自動模擬） |
| `set mock fault <1\|0\|module\|laser\|tec>` | 注入或清除模組／雷射／TEC 安全故障 |
| `set mock reset` | 重置 Mock 模擬狀態至預設值（25.0 °C、無故障） |
