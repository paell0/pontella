ARG BASE=22.04
FROM ubuntu:${BASE}
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    xvfb xauth xdotool fontconfig fonts-dejavu-core libgl1 libegl1 libwayland-client0 libwayland-cursor0 \
    libwayland-egl1 libdrm2 libgbm1 libvulkan1 && useradd -m tester
USER tester
WORKDIR /home/tester
ENV QT_QPA_PLATFORM=xcb PONTELLA_LOOPBACK=1
CMD xvfb-run -a bash -ec 'cp /packages/*.AppImage ./Pontella && chmod +x ./Pontella; \
    ./Pontella --appimage-extract-and-run --lang en --check | grep "^encryption: openssl, OpenSSL 3"; \
    ./Pontella --appimage-extract-and-run --lang en & pid=$!; \
    timeout 25 xdotool search --sync --onlyvisible --name "^Pontella$"; \
    kill -0 "$pid"; test -d Data; echo "Offline window opened"'
