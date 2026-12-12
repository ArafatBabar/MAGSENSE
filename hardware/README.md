# MagSense Rev 2.0 Hardware Design (KiCad 9)

Open-source 6-layer PCB, schematic, portable component libraries, 3D STEP models, and manufacturing Gerbers for the **Megnito Rev 2.0** (`5× MMC5983MA` + `STM32G431CBT6`) magnetic imaging array.

---

## Directory Layout

```text
hardware/
├── README.md                          # This guide
├── datasheets/                        # 10 IC/component datasheets (STM32G431, MMC5983MA, TLT9251VLE, etc.)
└── rev2_megnito_kicad/
    ├── kicad_project/                 # Open Megnito.kicad_pro in KiCad 9.0+
    │   ├── Megnito.kicad_pro          # Project settings (configured for relative ../manufacturing/gerbers/)
    │   ├── Megnito.kicad_sch          # Complete schematic
    │   ├── Megnito.kicad_pcb          # 6-layer 50.05 × 50.05 mm routed layout
    │   ├── sym-lib-table              # Portable project symbol table (${KIPRJMOD}/../libraries/...)
    │   └── fp-lib-table               # Portable project footprint table (${KIPRJMOD}/../libraries/...)
    ├── libraries/                     # Bundled custom KiCad symbols, footprints & 3D STEP models
    │   ├── MMC5983MA/
    │   ├── PTS815SJG250SMTRLFS/
    │   ├── TLT9251VLEXUMA1/
    │   ├── TPS2115ADRBT/
    │   ├── TPS7A0233DBVR/
    │   └── MCP1700-3302E_TO/
    └── manufacturing/
        ├── MagSense_Rev2_Gerbers.zip  # Direct fab-ready archive (JLCPCB / PCBWay)
        └── gerbers/                   # 6 copper layers, mask, paste, silkscreen, PTH/NPTH drills & .gbrjob
```

---

## Opening & Editing in KiCad

1. Install **KiCad 9.0+** (built with KiCad `9.0.0`).
2. *(Optional for SparkFun Qwiic/JST 3D models & library editing)* In KiCad **Plugin and Content Manager (PCM)**, install **`SparkFun KiCad Libraries`** (`com_github_sparkfun_SparkFun-KiCad-Libraries`). *(Note: embedded symbols/footprints in `.kicad_sch`/`.kicad_pcb` still open even without PCM installed.)*
3. Open `rev2_megnito_kicad/kicad_project/Megnito.kicad_pro`.
4. Project-local `sym-lib-table`, `fp-lib-table`, and `.stp` 3D model paths use `${KIPRJMOD}` relative references pointing into `../libraries/`, so custom parts (`MMC5983MA`, `TLT9251VLEXUMA1`, `TPS2115ADRBT`, `TPS7A0233DBVR`, `PTS815SJG250SMTRLFS`, `MCP1700-3302E_TO`) work immediately on Windows, Linux, and macOS.

---

## PCB Fabrication Specifications (`Megnito-job.gbrjob`)

| Parameter | Specification |
|---|---|
| **Dimensions** | `50.05 × 50.05 mm` |
| **Layer Stackup** | `6` Copper Layers (`F.Cu`, `In1.Cu`, `In2.Cu`, `In3.Cu`, `In4.Cu`, `B.Cu`) |
| **Board Thickness** | `1.6 mm` |
| **Min Trace / Space** | `0.15 mm` min width / `0.20 mm` clearance (`PadToPad`, `PadToTrack`, `TrackToTrack`) |
| **Ready Archive** | Upload `rev2_megnito_kicad/manufacturing/MagSense_Rev2_Gerbers.zip` directly to your PCB manufacturer |

---

## Known Rev 2.0 Notes Before Re-Spinning

- For **Rev 2.1**, consider adding a dedicated `3.3 V -> 5 V` CMOS buffer (`SN74AHCT1G125`) in front of `D4` (`XL-2020RGBC-WS2812B` on `PB1`) and an external `BOOT0` pull-down option isolated from `FDCAN1_RX` (`PB8`). See [`../docs/HARDWARE_BRINGUP_AND_ERRATA.md`](../docs/HARDWARE_BRINGUP_AND_ERRATA.md).
