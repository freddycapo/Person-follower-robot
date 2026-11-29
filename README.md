# Pasqualo

Robot **person follower** su Raspberry Pi 5 + AI HAT+ (Hailo-8L, 13 TOPS) e **STM32** per il controllo a basso livello.

- **Pi 5 (ROS 2)**: percezione (camera + Hailo) e controllo ad alto livello. Decide quanta coppia chiedere a ogni ruota.
- **STM32**: legge i sensori, chiude l'anello di coppia dei motori e manda la telemetria al Pi.
- Pi e STM32 parlano via **UART** con [uart-lib](https://github.com/freddycapo/uart-lib), la stessa libreria su entrambi i lati.

## Architettura

```
                      Raspberry Pi 5 (ROS 2 Jazzy, container)                               STM32
 ┌────────────────────────────────────────────────────────────────────────────┐
 │ camera_ros ──/image_raw──► pasqualo_perception ──/person/target──┐        │
 │  (IMX708)                   (detection Hailo + tracking)          ▼        │
 │                                                pasqualo_control           │
 │                                     follower: target ──► v, ω desiderate  │
 │                                     wheel controller: v, ω + stato ruote  │
 │                                                       ──► coppie ruote    │
 │                                                          │                │
 │                                        /wheel/torque_cmd ▼                │
 │   /imu, /wheel/states, /tof/*,  ◄──────── pasqualo_hub ──────── UART ─────┼──► anello di coppia motori
 │   /battery, /diagnostics                 (unico proprietario      921600  │◄── encoder, IMU, ToF, batteria
 │                                            della UART)                     │
 └────────────────────────────────────────────────────────────────────────────┘
```

| Pacchetto | Ruolo | Stato |
|---|---|---|
| `pasqualo_hub` | Bridge UART ↔ STM32: telemetria → topic, `/wheel/torque_cmd` → frame. Conterrà `UartLink` (termios + framing uart-lib). | `UartLink` e `hub_node` da scrivere |
| `pasqualo_perception` | Rileva e traccia la persona da seguire (HailoRT C++, HEF per **hailo8l**) e pubblica il target. | vuoto |
| `pasqualo_control` | Controllo ad alto livello: follower (target → v, ω) e controllore ruote (→ coppie). | vuoto |
| `pasqualo_description` | URDF/xacro: `base_link`, ruote, `camera_link`, `imu_link`, frame dei ToF. | vuoto |
| `pasqualo_bringup` | `robot.launch.py`, che avvia tutto (usato dal servizio compose `robot`). | vuoto |

Regole:
- **Solo `hub_node` apre la UART.** Gli altri nodi parlano con l'STM32 solo tramite topic.
- **Sicurezza:** l'STM32 azzera la coppia se non riceve comandi entro un timeout (watchdog). Anche `pasqualo_control`
  pubblica coppia zero quando perde il target o i dati delle ruote.

## Protocollo UART (uart-lib)

Frame sulla linea: `COBS([msg_id][seq][payload][crc16 LE]) 0x00`. I messaggi sono definiti in un posto solo,
`uart-msg.h` (macro `MSG_LIST`), e usati sia dal firmware sia dal Pi. Range degli ID:
`0x01-0x3F` telemetria STM→Pi · `0x40-0x7F` comandi periodici Pi→STM · `0x80-0xBF` comandi one-shot con ACK · `0xF0-0xFF` sistema.

Ci sono già `IMU` (0x01) e `SERVO` (0x40). Per il follower servono anche, per esempio, una richiesta di coppia per ruota
(Pi→STM, periodica), lo stato delle ruote dagli encoder, i ToF, la batteria e un heartbeat.

Per aggiungere un messaggio:
1. Nel repo `uart-lib`: struct packed con `static_assert` sulla dimensione, poi una riga in `MSG_LIST`. Commit e push.
2. Qui: `git -C src/pasqualo_hub/third_party/uart-lib pull`, poi committate il nuovo puntatore del submodule.
3. Aggiungete il messaggio al dizionario `MSG` in `scripts/fake_board.py`.
4. Aggiornate uart-lib anche nel firmware STM32.

**Senza STM32:** `scripts/fake_board.py` crea una seriale finta in `/tmp/ttyFAKE` e stampa i frame decodificati.
Lanciate il nodo che apre la UART con `port:=/tmp/ttyFAKE`.

## Ambiente di sviluppo

Il codice del robot è **C++ (C++20, rclcpp)**. Tutto gira in un dev container **ROS 2 Jazzy (Ubuntu 24.04, arm64)** sul Pi stesso.
L'host (Raspberry Pi OS Bookworm) tiene solo kernel, driver e Docker.

| Cosa | Dove | Note |
|---|---|---|
| Driver PCIe Hailo + firmware | host (`hailo-all` 4.20) | non si tocca dal container |
| libhailort / `hailortcli` / `hailo_platform` | container, compilati da sorgente | **stessa versione del driver host** (`HAILORT_VERSION` nel Dockerfile) |
| libcamera (fork Raspberry Pi, PiSP) + `camera_ros` | container | Ubuntu non ha il supporto camera per Pi 5 |
| Nav2, robot_localization, ros2_control, vision_msgs | container (apt) | |

### Primo avvio

1. Da VS Code sul PC: **Remote-SSH** sul Pi → apri `~/pasqualo` → *Dev Containers: Reopen in Container*.
   (In alternativa da terminale: `cd docker && docker compose up -d dev && docker compose exec dev bash`.)
2. Dopo il clone: `git submodule update --init` (uart-lib).
3. Dentro il container:
   ```bash
   scripts/check_env.sh      # verifica ROS, Hailo, camera, UART, I2C, GPIO, modelli
   cb                        # colcon build (colcon_defaults.yaml: RelWithDebInfo, ccache, compile_commands)
   ```
   Dopo `cb` viene generato `build/compile_commands.json` unificato: clangd lo usa per
   autocompletamento, navigazione e clang-tidy. Il codice viene formattato con `.clang-format` (stile ROS 2) al salvataggio.

Alias nel container: `cb` (build), `cbp <pkg>` (build di un pacchetto), `ct` (test), `sws` (source del workspace).

### Configurazione per macchina: `docker/.env`

Copiato da `docker/.env.example`. Contiene `ROS_DOMAIN_ID`, `MODELS_DIR` (montata in `/models`),
UID e GID dei gruppi device dell'host.

## Struttura

```
.devcontainer/          devcontainer.json (usa docker/compose.yaml, servizio "dev")
docker/                 Dockerfile multi-stage, compose.yaml, entrypoint, bashrc
scripts/check_env.sh    diagnostica dell'ambiente
scripts/fake_board.py   STM32 finto su pseudo-seriale: decodifica e stampa i frame
src/                    workspace ROS 2 (vedi Architettura)
models/                 modelli .hef (gitignored)
firmware/               firmware STM32 (PlatformIO, si compila e si flasha dall'host)
```

Per aggiungere un nodo: ogni `CMakeLists.txt` ha già i `find_package` che servono e un blocco `add_executable`
commentato da scommentare.

## Note hardware (verificate sul Pi)

- **L'acceleratore è un Hailo-8L** (`Device Architecture: HAILO8L`): gli HEF vanno compilati o scaricati per `hailo8l`,
  quelli per `hailo8` non girano.
- **UART verso STM32: `/dev/ttyAMA0`** (GPIO14 TX / GPIO15 RX, abilitata con `dtparam=uart0=on`), 921600 8N1.
  `/dev/serial0` sul Pi 5 punta a `ttyAMA10`, che è il connettore di debug, non i pin GPIO. La console seriale non è attiva sulla UART0.
- **Camera**: IMX708 (Camera Module 3), via `camera_ros`.
- **GPIO**: libgpiod C++ (`gpiod.hpp`, v1.6; CLI `gpioinfo`/`gpioget`), chip `gpiochip0` (`pinctrl-rp1`).

## Manutenzione

- **Aggiornamento di HailoRT sull'host** (`apt upgrade` di `hailo-all`): aggiorna `HAILORT_VERSION` nel Dockerfile
  e la versione in `find_package(HailoRT ... EXACT)` di `pasqualo_perception`, poi ricostruisci l'immagine. `check_env.sh` segnala la discrepanza.
- **Rebuild dell'immagine**: VS Code → *Dev Containers: Rebuild Container*, oppure `docker compose -f docker/compose.yaml build dev`.
- **DDS**: `RMW_IMPLEMENTATION=rmw_cyclonedds_cpp` e rete host. Per vedere i topic da un PC (RViz/Foxglove)
  usa lo stesso `ROS_DOMAIN_ID`, oppure `foxglove_bridge` dal container.
- **Produzione**: `docker compose -f docker/compose.yaml --profile robot up -d robot` avvia `pasqualo_bringup/robot.launch.py`
  con riavvio automatico. Il workspace va prima compilato (`cb`) nel container dev.
