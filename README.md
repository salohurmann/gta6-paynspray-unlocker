# GTA 6 — Pay 'n' Spray Unlocker (Exclusive Vehicles)

Desbloqueador em memória para **GTA 6 (`game_scarlett_master.exe` v1.0.2.1 via VODKA)** que remove automaticamente a restrição de **Pay 'n' Spray** de veículos exclusivos/de missão — incluindo os carros da **garagem do Giorgio Gallo (Penthouse)** — permitindo reparar, customizar, pintar e **registrar/salvar** esses veículos normalmente na sua garagem!

> **English summary below** — scroll down for English instructions & technical details.

---

## Como funciona (Descoberta Técnica)

Ao tentar entrar em uma Pay 'n' Spray com certos veículos exclusivos (como os supercarros da garagem do Giorgio), o jogo bloqueia o acesso com a mensagem:
> *"As Pay 'n' Sprays não oferecem serviços para este veículo."* / *"Pay 'n' Sprays do not service this vehicle."*

Mesmo após remover rastreadores (`tracker`), o bloqueio permanece porque a engine anexa **dois Decorators ocultos** no `fwDecoratorExtension` (`CVehicle + 0x10`) do veículo:

| Decorator Hash | Tipo | Função |
|---|---|---|
| `0x4B4CB035` | `BOOL` (`TRUE`) | Bloqueio de serviço da Pay 'n' Spray em veículos exclusivos |
| `0x45EEBD7D` | `INT` (`0x916A77A2`) | Marcador de veículo exclusivo / proprietário restrito |

A DLL `pns_unlocker.dll` faz um hook leve e seguro em `PLAYER_PED_ID` (dentro da própria thread de script do jogo) e, a cada `1 segundo`:
1. Verifica o veículo em que o jogador está sentado.
2. **Somente** se detectar algum dos Decorators bloqueadores (`0x4B4CB035` ou `0x45EEBD7D`), chama `DECOR_REMOVE` (`0x85F775E2D4580A78`) para removê-los.
3. Também garante a remoção de eventuais rastreadores (`0x8C570222` e seus 5 itens) e limpa a flag `Stolen`, liberando imediatamente a entrada e o registro na Pay 'n' Spray.
4. Não altera nenhum arquivo do jogo em disco, não faz nenhuma conexão de rede e não interfere em veículos normais.

---

## Instalação e Uso (Português)

### Opção 1 — Baixar pronto (mais fácil)
1. Vá na aba [**Releases**](../../releases) e baixe o pacote `GTA6-PayNSpray-Unlocker-v1.0.0.zip`.
2. Extraia em qualquer pasta (por exemplo, dentro da sua pasta do VODKA).
3. Abra o GTA 6 normalmente pelo VODKA e dê dois cliques em **`Run_PayNSpray_Unlocker.bat`** (você também pode abrir o `.bat` antes — ele aguarda até 5 minutos o `vodka.exe` iniciar).
4. Entre no carro exclusivo e vá direto para a Pay 'n' Spray!

### Opção 2 — Deixar 100% automático toda vez que abrir o jogo
Adicione a linha abaixo no seu script de inicialização (`.ps1` ou `.bat`) logo antes de iniciar o `vodka.exe`:

**PowerShell:**
```powershell
Start-Process -FilePath "powershell.exe" -ArgumentList '-NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File "C:\caminho\para\inject.ps1" -Silent -WaitSeconds 120' -WindowStyle Hidden
```

**Batch (`.bat`):**
```bat
start "" /b powershell.exe -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File "C:\caminho\para\inject.ps1" -Silent -WaitSeconds 120
```

### Verificar se está ativo
Um arquivo `pns_unlocker.log` é criado automaticamente ao lado da DLL:
```text
[2026-12-29 14:20:31] Pay 'n' Spray Unlocker ACTIVE (7/7 natives OK, base=0x7FFFEB7A0000)
[2026-12-29 14:20:31] Unlocked exclusive vehicle for Pay 'n' Spray (#1, GUID=0x...)
```

---

## Como compilar do zero

Requisitos: **Visual Studio 2022** ou **Visual Studio Build Tools** com o componente *Desktop development with C++* (MSVC x64).

```bat
build.bat
```

Isso gera `pns_unlocker.dll` na raiz do projeto sem dependências externas (runtime estático `/MT`).

---

## English Overview

An open-source runtime unlocker for **GTA 6 (`game_scarlett_master.exe` v1.0.2.1 running via VODKA)** that lifts the Pay 'n' Spray service restriction on exclusive/mission-locked vehicles (such as cars from **Giorgio Gallo's Penthouse garage**), allowing you to repair, customize, and register them as personal vehicles.

### How it works
Exclusive vehicles carry two hidden decorators on their `fwDecoratorExtension` (`0x4B4CB035` BOOL and `0x45EEBD7D` INT) that make Pay 'n' Sprays refuse service even after trackers are removed.
`pns_unlocker.dll` resolves the required script natives dynamically via `.pdata` exception entries, hooks `PLAYER_PED_ID` safely on the game's script thread, and automatically calls `DECOR_REMOVE` (`0x85F775E2D4580A78`), removes any tracker parts, and clears the stolen flag whenever the player sits in a blocked vehicle.

### Quick Start
1. Download the prebuilt zip from [**Releases**](../../releases) (or compile it yourself with `build.bat`).
2. Extract it anywhere and run **`Run_PayNSpray_Unlocker.bat`** before or after launching GTA 6 through VODKA.
3. Drive your exclusive car straight into any Pay 'n' Spray!

### Compatibility
- Target binary: `game_scarlett_master.exe` v1.0.2.1 (`TimeDateStamp = 0x6AF783D4`, `SizeOfImage = 0x0B06D000`)
- Runtime: VODKA (Windows x64)
- Fully offline, memory-only, zero game files modified on disk.

---

## Licença / License

Distribuído sob a licença [MIT](LICENSE).
