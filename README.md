# Wear Hat, Mask & Glasses Together — GTA VI

![Wear Hat, Mask & Glasses Together](assets/cover.jpg)

A lightweight, zero-dependency C++20 ASI plugin for **GTA VI (PC / Build 1.0.2.1 · VODKA / Larp / VISE)** that removes cross-slot head accessory conflicts so you can wear a **balaclava / ski mask / bandana / mask** together with **glasses**, a **hat / cap / helmet**, and **headphones** at the same time.

---

## Features / Возможности

**English:**
- Works **automatically out of the box** — no hotkeys, no sound beeps
- Combine **Balaclava / Ski Mask / Bandana + Glasses + Hat / Cap / Helmet + Headphones** simultaneously via the Items Wheel or Wardrobe
- Preserves normal **same-slot replacement** (a new Hat still replaces your old Hat, a new Mask replaces your old Mask, new Glasses replace old Glasses, etc.)
- Regular clothes, hair, beards, and full outfits remain **100% untouched**
- Every combo pair can be toggled individually in `hat_mask_combo.toml`
- Zero external runtime dependencies (`/MT` static CRT)

**Русский:**
- Работает **автоматически** сразу после запуска — без хоткеев и без писка
- Можно одновременно надевать **балаклаву / лыжную маску / бандану + очки + кепку / шляпу / шлем + наушники** через колесо предметов или гардероб
- Обычная **замена внутри одного слота** сохранена (новая кепка заменяет старую, новая маска — старую, очки — старые и т.д.)
- Обычная одежда, причёски, бороды и костюмы **никак не затрагиваются**
- Каждую пару совмещений можно отдельно включить/выключить в `hat_mask_combo.toml`
- Без внешних зависимостей (статическая сборка `/MT`)

## Screenshot

![Hat, Mask & Glasses combined in-game](assets/screenshot.jpg)

## Installation / Установка

1. Download the latest archive from [Releases](../../releases) (`WearHatMaskGlassesTogether_GTA6_v1.0.0.zip`).
2. Extract `hat_mask_combo.asi` and `hat_mask_combo.toml` into your VODKA / larp `mods\` folder (usually `%LOCALAPPDATA%\VODKA\mods\`).
3. Launch GTA VI and equip your hat, glasses, mask, and headphones together!

## Configuration (`hat_mask_combo.toml`)

```toml
enabled = true
allow_hat_with_mask = true
allow_glasses_with_mask = true
allow_hat_with_glasses = true
allow_headphones_combo = true
debug_log = false
```

## Building from Source

Requires Visual Studio 2022 Build Tools (x64 MSVC):

```powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1
```

## License

MIT License — see [LICENSE](LICENSE).
