# Wear Hat, Mask & Glasses Together (GTA VI)

![Wear Hat, Mask & Glasses Together](assets/cover.jpg)

Mod for **GTA VI (build 1.0.2.1 · VODKA / VISE)** that lets you wear a hat/cap, a balaclava/mask/bandana, glasses, and headphones at the same time — the game won't automatically strip your other accessories anymore.

Just equip everything like normal through the Items Wheel or Wardrobe. Swapping to another hat still replaces your old hat, another mask replaces your old mask, and regular clothes/hair aren't touched at all.

![Hat, Mask & Glasses combined in-game](assets/screenshot.jpg)

## Installation

1. Download the latest archive from [Releases](../../releases).
2. Drop `hat_mask_combo.asi` and `hat_mask_combo.toml` into your VODKA / larp `mods\` folder (usually `%LOCALAPPDATA%\VODKA\mods\`).
3. Launch the game and combine whatever you want.

In `hat_mask_combo.toml` you can toggle individual combos on or off (`allow_hat_with_mask`, `allow_glasses_with_mask`, `allow_hat_with_glasses`, `allow_headphones_combo`).

---

## Описание (RU)

Мод для **GTA VI (билд 1.0.2.1 · VODKA / VISE)**, который позволяет надевать кепку/шляпу, балаклаву/маску/бандану, очки и наушники одновременно — игра больше не снимает остальные аксессуары сама.

Просто надеваете всё как обычно через колесо предметов или гардероб. Обычная замена при этом работает как надо: новая кепка заменяет старую, новая маска — старую, а одежда и причёски никак не затрагиваются.

**Установка:**
1. Скачайте последний архив из раздела [Releases](../../releases).
2. Закиньте `hat_mask_combo.asi` и `hat_mask_combo.toml` в папку `mods\` лаунчера VODKA / larp (обычно `%LOCALAPPDATA%\VODKA\mods\`).
3. Запускайте игру и собирайте любые комбо.

В `hat_mask_combo.toml` можно отдельно включить или выключить нужные сочетания (`allow_hat_with_mask`, `allow_glasses_with_mask`, `allow_hat_with_glasses`, `allow_headphones_combo`).

## Build from source

Requires Visual Studio 2022 Build Tools (x64):

```powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1
```

## License

[MIT](LICENSE)
