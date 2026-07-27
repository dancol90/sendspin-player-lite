# Build senspin-player-lite for ARM64 Alpine Linux in Docker

To build this project on a different host that is not an ARM64 machine, we need to setup Docker emulation with:

```bash
docker run --privileged --rm tonistiigi/binfmt --install all
```

Then run an ARM64 Alpine container:

```bash
docker run --rm -it --platform linux/arm64 -v ./arm64-bin:/output alpine
```

Inside the container, install deps and build tools:

```bash
apk add build-base cmake alsa-lib-dev git linux-headers
```

Then, build sendspin-player-lite:

```bash
# Fetch code
git clone https://github.com/dancol90/sendspin-player-lite.git /root/sources
cd /root/sources

# Build
cmake -B build .
cmake --build build

# Copy binaries to host folder
cp /root/sources/build/sendspin-player-lite /output/
```

Finally, transfer `./arm64-bin/sendspin-player-lite` to your Alpine Pi.
