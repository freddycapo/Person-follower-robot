# Pasqualo

Robot su Raspberry Pi 5 + AI HAT+ (Hailo-8L, 13 TOPS), ESP32 come hub hardware via UART,
percezione/SLAM su ROS 2 e assistente vocale ("ehi pasqualo": wake word → STT → LLM → TTS).

## Ambiente di sviluppo

Il codice del robot è **C++ (C++20, rclcpp)**. Tutto gira in un dev container **ROS 2 Jazzy (Ubuntu 24.04, arm64)** sul Pi stesso.
L'host (Raspberry Pi OS Bookworm) tiene solo kernel, driver e Docker.

| Cosa | Dove | Note |
|---|---|---|
| Driver PCIe Hailo + firmware | host (`hailo-all` 4.20) | non si tocca dal container |
| libhailort / `hailortcli` / `hailo_platform` | container, compilati da sorgente | **stessa versione del driver host** (`HAILORT_VERSION` nel Dockerfile) |
| libcamera (fork Raspberry Pi, PiSP) + `camera_ros` | container | Ubuntu non ha il supporto camera per Pi 5 |
| Nav2, slam_toolbox, RTAB-Map, robot_localization, ros2_control | container (apt) | |
| Stack voce C++: llama.cpp, whisper.cpp, ONNX Runtime, espeak-ng | container, `/opt/{llama.cpp,whisper.cpp,onnxruntime}` | `find_package(llama/whisper/onnxruntime)` |

### Primo avvio

1. Da VS Code sul PC: **Remote-SSH** sul Pi → apri `~/pasqualo` → *Dev Containers: Reopen in Container*.
   (In alternativa da terminale: `cd docker && docker compose up -d dev && docker compose exec dev bash`.)
2. Il primo build dell'immagine richiede parecchio tempo (HailoRT, libcamera e llama.cpp si compilano).
3. Dentro il container:
   ```bash
   scripts/check_env.sh      # verifica ROS, Hailo, camera, UART, I2C, GPIO, audio, stack voce
   cb                        # colcon build (colcon_defaults.yaml: RelWithDebInfo, ccache, compile_commands)
   ```
   Dopo `cb` viene generato `build/compile_commands.json` unificato: clangd lo usa per
   autocompletamento, navigazione e clang-tidy. Formattazione con `.clang-format` (stile ROS 2) al salvataggio.

Alias utili nel container: `cb` (build), `cbp <pkg>` (build di un pacchetto), `ct` (test), `sws` (source del workspace).

### Configurazione per macchina: `docker/.env`

Copiato da `docker/.env.example`. Contiene `ROS_DOMAIN_ID`, `MODELS_DIR` (montata in `/models`;
sul Pi punta per ora a `~/voce_ai/models`), UID e GID dei gruppi device dell'host.

## Struttura

```
.devcontainer/          devcontainer.json (usa docker/compose.yaml, servizio "dev")
docker/                 Dockerfile multi-stage, compose.yaml, requirements voce, entrypoint
scripts/check_env.sh    diagnostica dell'ambiente
scripts/fake_board.py   scheda finta su pseudo-seriale: decodifica e stampa i frame inviati da hub_node
src/                    workspace ROS 2
  pasqualo_bringup      launch e parametri (robot.launch.py usato dal servizio compose "robot")
  pasqualo_description  URDF/xacro
  pasqualo_hub          bridge UART ↔ ESP32 (motori DC, encoder, servo, 3 ToF, IMU, alimentazione/SoC, pulsante)
  pasqualo_perception   inferenza su Hailo (HailoRT C++), camera (libcamera / camera_ros)
  pasqualo_voice        wake word / STT / LLM / TTS → azioni (llama.cpp, whisper.cpp, onnxruntime)
  pasqualo_teleop       teleoperazione con controller PS5 (per ora: testa pan/tilt)
models/                 modelli (gitignored)
firmware/               firmware ESP32 (PlatformIO, si compila/flasha dall'host)
```

## Testa pan/tilt con il controller PS5

```
game_controller_node --/joy--> head_teleop --/head/command--> hub_node --UART (uart-lib)--> scheda --> servo
                                            (JointState, rad)           frame SERVO 0x40, ch 15 pan / 14 tilt
```

- **Protocollo**: [uart-lib](https://github.com/freddycapo/uart-lib) è un git submodule in
  `src/pasqualo_hub/third_party/uart-lib` (dopo il clone: `git submodule update --init`). È la stessa libreria
  del firmware, quindi i messaggi (`uart-msg.h`) sono definiti in un posto solo. Quando aggiungete un messaggio:
  `git -C src/pasqualo_hub/third_party/uart-lib pull` e committate il nuovo puntatore del submodule.
- **`hub_node`** è l'unico nodo che apre la UART. Riceve `/head/command` (`sensor_msgs/JointState`, nomi `head_pan`/`head_tilt`,
  pan > 0 = sinistra, tilt > 0 = su), applica limiti/offset/inversione da `pasqualo_hub/config/hub.yaml` e
  invia un frame solo quando un angolo cambia (max 50 Hz). Non invia niente prima del primo comando. Se la scheda non è collegata riprova ad aprire la porta ogni 2 s.
- **Comandi**: stick destro = muove la testa (in velocità), **R1** = turbo, **triangolo** = testa al centro.
  Mappatura e velocità in `pasqualo_teleop/config/ps5.yaml`.

**Abbinare il controller (una volta, sull'host):** tieni premuti **PS + Create** finché la luce lampeggia, poi
```bash
bluetoothctl
  scan on            # aspetta "Wireless Controller" e annota il MAC
  pair <MAC>
  trust <MAC>
  connect <MAC>
```
Le volte successive basta premere PS. Controllo: `ls /dev/input/js*` sull'host.

**Avvio (nel container):**
```bash
ros2 launch pasqualo_teleop head_teleop.launch.py                    # scheda vera su /dev/ttyAMA0
ros2 launch pasqualo_teleop head_teleop.launch.py log_frames:=true   # + stampa ogni frame inviato
```

**Senza scheda:** in un terminale `scripts/fake_board.py`, in un altro
`ros2 launch pasqualo_teleop head_teleop.launch.py port:=/tmp/ttyFAKE`. La scheda finta stampa i comandi SERVO decodificati.

**Se gli assi sono invertiti o i bottoni non corrispondono**: `ros2 topic echo /joy`, poi correggi `invert_*`/`axis_*`/`button_*`
in `ps5.yaml`. Se invece è il servo a girare al contrario, correggi `invert`/`offset_deg` in `hub.yaml`.

## Note hardware (verificate sul Pi)

- **L'acceleratore è un Hailo-8L** (`Device Architecture: HAILO8L`): gli HEF vanno compilati/scaricati per `hailo8l`,
  quelli per `hailo8` non girano.
- **UART verso ESP32: `/dev/ttyAMA0`** (GPIO14 TX / GPIO15 RX, abilitata con `dtparam=uart0=on`).
  `/dev/serial0` sul Pi 5 punta a `ttyAMA10`, che è il connettore di debug, non i pin GPIO. La console seriale non è attiva sulla UART0.
- **Audio**: microfono USB in cattura, MAX98357A (I2S) in riproduzione. I numeri di scheda ALSA possono cambiare
  al boot: usa i nomi, es. `plughw:CARD=Device` (mic) e `plughw:CARD=MAX98357A` (casse). Nel container è disponibile
  anche il server pipewire-pulse dell'host (`PULSE_SERVER`), se è attiva una sessione utente.
- **Camera**: IMX708 (Camera Module 3), via `camera_ros`.
- **GPIO** (futuro pulsante soft-latch): libgpiod C++ (`gpiod.hpp`, v1.6; CLI `gpioinfo`/`gpioget`), chip `gpiochip0` (`pinctrl-rp1`).

## Note C++

- Ogni pacchetto C++ ha già nel `CMakeLists.txt` i `find_package` delle librerie che gli servono, con il target da linkare
  in commento: per aggiungere un nodo basta scommentare il blocco `add_executable`.
- **llama.cpp e whisper.cpp hanno ognuno la propria copia di ggml**: mettili in nodi (eseguibili) separati, ad esempio
  `stt_node` e `llm_node`, e non linkarli insieme. Con ROS è comunque la separazione naturale.
- Modelli: whisper.cpp usa modelli `ggml-*.bin` (`/opt/whisper.cpp/models/download-ggml-model.sh small`), llama.cpp usa i `.gguf`
  che hai già. Piper e Kokoro sono `.onnx` e girano con ONNX Runtime; Piper richiede espeak-ng per i fonemi.
- Python resta nel container solo per gli strumenti ROS (launch file, `ros2` CLI).

## Manutenzione

- **Aggiornamento di HailoRT sull'host** (`apt upgrade` di `hailo-all`): aggiorna `HAILORT_VERSION` nel Dockerfile
  alla nuova versione e ricostruisci l'immagine. `check_env.sh` segnala la discrepanza.
- **Rebuild dell'immagine**: VS Code → *Dev Containers: Rebuild Container*, oppure `docker compose -f docker/compose.yaml build dev`.
- **DDS**: `RMW_IMPLEMENTATION=rmw_cyclonedds_cpp` e rete host. Per vedere i topic da un PC (RViz/Foxglove)
  usa lo stesso `ROS_DOMAIN_ID`, oppure `foxglove_bridge` dal container.
- **Produzione**: `docker compose -f docker/compose.yaml --profile robot up -d robot` avvia `pasqualo_bringup/robot.launch.py`
  con riavvio automatico.
