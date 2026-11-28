# Ambiente ROS per le shell del container
source "/opt/ros/${ROS_DISTRO}/setup.bash"
source /opt/deps_ws/install/setup.bash
[ -f /ws/install/setup.bash ] && source /ws/install/setup.bash
if [[ $- == *i* ]]; then
  source /usr/share/colcon_argcomplete/hook/colcon-argcomplete.bash 2>/dev/null || true
  eval "$(register-python-argcomplete ros2 2>/dev/null)" || true
fi

# unisce i compile_commands.json dei pacchetti in /ws/build per clangd
merge_cc() {
  python3 - <<'PY'
import glob, json
out = []
for f in glob.glob('/ws/build/*/compile_commands.json'):
    out += json.load(open(f))
json.dump(out, open('/ws/build/compile_commands.json', 'w'), indent=1)
PY
}
cb()  { (cd /ws && colcon build "$@") && merge_cc && source /ws/install/setup.bash; }
cbp() { cb --packages-select "$@"; }
alias ct='(cd /ws && colcon test && colcon test-result --verbose)'
alias sws='source /ws/install/setup.bash'
