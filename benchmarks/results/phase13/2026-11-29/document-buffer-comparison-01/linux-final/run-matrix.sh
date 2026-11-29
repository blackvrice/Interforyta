set -eu
uname -a > /out/matrix-environment.log
lscpu >> /out/matrix-environment.log
cat /sys/fs/cgroup/cpu.max /sys/fs/cgroup/memory.max >> /out/matrix-environment.log
c++ --version >> /out/matrix-environment.log
python3 /ui/tools/document_buffer_study.py run --exe /out/build/gui_document_buffer_study --output /out/matrix --platform linux-gcc-docker-wsl2
