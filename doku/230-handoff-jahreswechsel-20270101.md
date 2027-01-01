# 230 - Handoff 01.01.2027: der Testtag am HY310, die Etappen 1 bis 3 vor `v0.98-beta`, was offen ist

Davor: `doku/229` (10.11.2026). Aufgabenliste: `TODO.md` 2.155 bis 2.158, 4.21 bis 4.23. Zahlen mit Quelle in den genannten Paketen.

## 1 Was seit dem 10.11. passiert ist

| Datum | Was | Wo |
|---|---|---|
| 13.11.-01.12. | Souks (#11, HY300 mit Firmware 2023-12): `test1` bis `test3`. Debian läuft, Wand schwarz | `arbeit/issue11-hy300-dec2023-20261111/` |
| 16./17.11. | Kernel `0352` bis `0357` nach cstengers Durchsicht (cpu_comm, eMMC) | TODO 2.151, 2.152 |
| 01.12. | calumchisholm (#16 bis #22, `u-boot#3`): Entscheidung eigenes Board, einzelne Commits statt ganzer PRs | `arbeit/calum-x1bq-20261201/ENTSCHEIDUNGEN.md` |
| 25.12. | smj-0712 (#7, PR #31): WLAN auf dem AIC8801 läuft, der Treiber beantwortet jetzt die Bindungsanfrage | `mainline/patches/aic8800/` `0011` |
| 31.12. | Testtag HY310, alles in einem Abbild; Stoß-Erkennung der Trapezkorrektur. Gemergt am 01.01. (`15b71087`) | TODO 2.155, `arbeit/sammel-test-20261224/` |
| 01.01. | Ursache des Kodi-Lecks (#24) gefunden, Kodi mit dem Fix gebaut und gemessen: +34,6/s vorher, 0 nachher | `rootfs/kodi/`, `arbeit/issue24-speicherleck-20261224/` |
| 01.01. | Gerät ohne HDCP-2.2-Schlüssel bekam weder HDMI-Treiber noch Launcher (Souks' Protokoll); behoben, am HY310 mit drei Starts nachgestellt | TODO 2.157 |
| 01.01. | `test4`, dann `test5` für Souks: seine Panel-Leitungen PH19/PH15 und der HDCP-Fix | `arbeit/souks-test4-20261231/` |
| 01.01. | Geräte-Profile: T08 `fw20241211`, `fw20241225`, Steckbriefe #29 und #30; Board `lcd-2c-713-5755a` mit calumchisholms Schaltern | TODO 4.22, 4.23 |

## 2 Der Plan (Marco, 01.01.2027)

Ein Release `v0.98-beta` für HY310, HY300PRO-G-EU und L018. Etappen: 1 Kleinkram, 2 Geräte-Profile, 3 calumchisholms Board, 4 Testabbilder für die
Wartenden, 5 Abnahme auf allen drei Geräten, 6 Release. Bluetooth (PR #18), USB-Player (#21), YouTube (#14) und das Licht bei lautem Ton danach.

Entschieden: Profil für jedes sauber belegte Gerät, Testabbild nur für die, die testen wollen; PR #29 als Steckbrief; das Release wartet nicht auf
calumchisholms Test; je Gerät bleibt nur das neueste Testabbild, das alte bis zur Bestätigung des neuen. In Issues eine Nachricht je Stand.

## 3 Offen

- **Abnahme:** HY300PRO-G-EU und L018 haben nichts seit `v0.97` gesehen. U-Boot `0114` bis `0116` und Kernel `0360` liefen auf keinem Gerät von uns.
- **Testabbilder:** X1BQ gebaut, nicht veröffentlicht; T08 (#7, #10) und HY300 (#8) mit WLAN-Fix zu bauen.
- **Warten auf Antworten:** Souks (`test5`), #13 (eMMC-Größe, `REPORT.txt`), #25 (`identify`-Zeile), PR #28 (welcher Funkchip).
- **Aufräumen zum Release:** die Release-Seite (14 Einträge), Liste vorher zeigen.

## 4 Merken

- `h713-tv@video1` gibt es nicht immer: die Nummer des Videogeräts wechselt (HY310 am 01.01.: `video3`).
- systemd führt `ExecStartPost` nicht aus, wenn `ExecStart` scheitert; ein Rückfall dort braucht `ExecStart=-`.
- Die Pin-Treiberstärke hat auf dem H713 vier Bit je Pin, nicht zwei.
- Eigene Debian-Pakete bekommen `+0h713.<n>`: über Debians Stand, unter einem Sicherheitsupdate.
