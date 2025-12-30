# OpenGL_test

Jednoduchý benchmark pro porovnání renderovacích režimů (CPU, legacy OpenGL, shader OpenGL, Metal) s různými workloady.

## Spuštění

```
./OpenGL_test [options]
```

## Přepínače

- `--renderer=cpu|gl_legacy|gl_adv|metal`
  - Volba rendereru.
- `--benchmark`
  - Zapne benchmark mód (automatické měření a export výsledků).
- `--mode=static|dynamic`
  - `static`: kostky se točí, kamera stojí.
  - `dynamic`: kostky se točí + kamera obíhá kolem scény.
- `--n=SIDE` nebo `-n SIDE`
  - Délka strany mřížky (celkem `n^3` kostek).
- `--n-list=3,5,7`
  - Seznam hodnot `n` pro více běhů.
- `--duration=SECONDS`
  - Délka měřeného úseku.
- `--warmup=SECONDS`
  - Warm‑up fáze před měřením.
- `--seed=INT`
  - Seed pro deterministické rozložení/rotace.
- `--vsync=0|1`
  - VSync off/on.
- `--res=WIDTHxHEIGHT`
  - Rozlišení okna (např. `1920x1080`).
- `--gpu-timing=0|1`
  - Zapne odhad GPU času přes `glFinish`.
- `--output-dir=PATH`
  - Cílová složka pro výsledky.
- `--wire-cube=0|1` nebo `--wire-cube`
  - Vykreslí jen jednu drátovou krychli (12 hran) místo rubikových kostek.

## Výstupy

V benchmark módu se generují:

- **JSON** (souhrn) – metadata + agregované statistiky (median/p95/p99/min/max) pro `frame_ms`, `update_ms`, `render_build_ms`, `present_ms` a volitelně `gpu_ms`.
- **CSV** (průběhy) – per‑frame hodnoty:
  - `frame,dt_ms,update_ms,render_ms,present_ms[,gpu_ms]`

Názvy souborů obsahují timestamp a režim (např. `gl_adv_dynamic_n5_YYYYMMDD_HHMMSS.json` a `..._frames.csv`).

## Příklady

```
./OpenGL_test --renderer=gl_adv --mode=static -n 5 --benchmark --duration=15 --warmup=3 --vsync=0 --output-dir=results
```

```
./OpenGL_test --renderer=cpu --wire-cube --mode=dynamic -n 1 --benchmark --duration=10 --output-dir=results
```
