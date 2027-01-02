ARG BASE=22.04
FROM ubuntu:${BASE}
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    xvfb xauth xdotool fontconfig fonts-dejavu-core libgl1 libegl1 libwayland-client0 libwayland-cursor0 \
    libwayland-egl1 libdrm2 libgbm1 libvulkan1 && useradd -m tester
USER tester
WORKDIR /home/tester
ENV QT_QPA_PLATFORM=xcb PONTELLA_LOOPBACK=1
COPY test-appimage.sh /test-appimage.sh
CMD ["timeout", "-k", "5", "70", "xvfb-run", "-a", "bash", "/test-appimage.sh"]
