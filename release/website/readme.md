# Sound Meter

A dot-matrix sound level meter for ESP-Mosaico. It listens with the board's
microphone and shows how loud it is around you, in dB(A), on two screens you
swipe between.

## Features

- **Live level:** a ring of 60 dots from 30 dB to 110 dB fills up to the
  current level, and a single dot holds the loudest moment for 2 seconds. In
  the middle: the number, a word for it ("Quiet", "Conversation", "Busy
  street", "Loud"...) and the maximum and average since start.
- **Tap the number** to start the maximum and average again.
- **Last 2 minutes** (swipe left): one column of dots per 5 seconds, and how
  long it was over the warning level, for example "15 s over 85".
- **Too loud warning:** at or above the warning level (85 dB by default) the
  number, the words "Too loud" and that end of the ring turn orange, and the
  board gives a short double buzz, again every 5 seconds while it stays loud.
- **Settings** (swipe up from the bottom edge): Warn at (60 to 100 dB in 5 dB
  steps), Vibrate, Auto-rotate (the motion sensor keeps the top on top) and
  Dim screen (follows the board's Vibe Mode brightness and screen timeout).
- Works without Wi-Fi.

## Good to know

- **An estimate, not a certified instrument.** It uses the standard
  A-weighting and Fast (125 ms) response and was calibrated against a phone
  sound meter app, so expect it to be within a few dB.
- The buzz follows the board-wide haptics setting in Vibe Mode. With haptics
  off there, Vibrate shows "Off in Vibe Mode"; turn haptics on in Vibe Mode and
  open Sound Meter again.

---

# 点阵分贝仪

ESP-Mosaico 点阵分贝仪。用板载麦克风测量周围有多吵，单位 dB(A)，共两屏，左右滑动切换。

## 功能

- **实时音量：** 一圈 60 个点，从 30 dB 到 110 dB，点亮到当前音量；单独一个点保留 2 秒内的峰值。中间显示数值、对应的描述（如 "Quiet"、"Conversation"、"Busy street"、"Loud"）以及开始以来的最大值和平均值。
- **点按数值**可重新开始计算最大值和平均值。
- **最近 2 分钟**（向左滑动）：每 5 秒一列点阵，并显示超过警告音量的时长，例如 "15 s over 85"。
- **过响警告：** 达到警告音量（默认 85 dB）时，数值、"Too loud" 字样和环的相应部分变为橙色，设备短促振动两下，持续过响时每 5 秒再次振动。
- **设置**（从底部边缘上滑）：警告音量（60 至 100 dB，每档 5 dB）、振动、自动旋转（运动传感器保持画面朝上）和屏幕变暗（跟随 Vibe Mode 中的亮度和屏幕超时）。
- 无需 Wi-Fi。

## 注意

- **测量值为估算，并非认证仪器。** 采用标准 A 计权和 Fast（125 ms）响应，已对照手机分贝仪应用校准，误差通常在几 dB 以内。
- 振动跟随 Vibe Mode 中的全局触感反馈设置。若该设置关闭，振动一项会显示 "Off in Vibe Mode"；请在 Vibe Mode 中开启触感反馈后重新打开本应用。
