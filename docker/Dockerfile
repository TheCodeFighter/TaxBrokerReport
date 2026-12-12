# Stage 1: Development Environment
# Every Alpine base is pinned by the digest of the multi-arch index (x86-64 and arm64), so a moved
# tag cannot change a build. Dependabot's docker entry raises the tag and the digest together.
FROM alpine:3.25@sha256:69447917796609cfd4bc55d0e4989e311549510ca3c5ee4eb768e25dce5f78bc AS dev

# libxml2-dev is only for the XSD validation tests; the production image does not get it.
RUN apk add --no-cache \
    bash \
    boost-dev \
    ca-certificates \
    git \
    clang \
    clang-extra-tools \
    compiler-rt \
    cppcheck \
    doxygen \
    g++ \
    libc++-dev \
    libxml2-dev \
    cmake \
    ninja \
    gdb \
    lldb \
    valgrind \
    valgrind-scripts \
    linux-headers \
    make \
    nodejs \
    npm \
    perl

# lcov 1.16 comes from its release archive, checked by SHA-256. lcov 2 (up to 2.6) rejects GCC 15
# coverage data: it expects a taken branch on every line that ran, but GCC puts exception cleanup
# paths that never run on closing braces. The download from GitHub is tried up to three times.
RUN for wait_seconds in 30 90 0; do \
        wget -q -O /tmp/lcov.tar.gz \
            https://github.com/linux-test-project/lcov/releases/download/v1.16/lcov-1.16.tar.gz && \
            break; \
        [ "$wait_seconds" -gt 0 ] || exit 1; \
        echo "lcov download failed. Retrying in $wait_seconds s..."; \
        sleep "$wait_seconds"; \
    done && \
    echo "987031ad5528c8a746d4b52b380bc1bffe412de1f2b9c2ba5224995668e3240b  /tmp/lcov.tar.gz" | \
        sha256sum -c - && \
    tar -xzf /tmp/lcov.tar.gz -C /tmp && \
    make -C /tmp/lcov-1.16 install && \
    rm -rf /tmp/lcov.tar.gz /tmp/lcov-1.16

WORKDIR /workspace

CMD ["/bin/bash"]

# Stage 2: Frontend. Builds the four files that the server embeds (see frontend/).
# `npm ci --ignore-scripts` installs exactly the versions of package-lock.json and never runs an
# install script of a dependency. The files are written to /workspace/build/frontend/dist.
FROM alpine:3.25@sha256:69447917796609cfd4bc55d0e4989e311549510ca3c5ee4eb768e25dce5f78bc AS frontend

RUN apk add --no-cache nodejs npm

WORKDIR /workspace/frontend
COPY frontend/package.json frontend/package-lock.json ./
RUN npm ci --ignore-scripts

COPY frontend/ ./
# The Manual page is built from the user guide (frontend/build/manual.ts reads ../docs/user).
COPY docs/user/ /workspace/docs/user/
RUN npm run build

# Stage 2b: only the four built frontend files, for `docker buildx build --target frontend-dist
# --output type=local,dest=<folder>`: the Windows and macOS package jobs (no Docker build of the
# program there) get the same files that the Linux build embeds, without Node on the runner.
FROM scratch AS frontend-dist
COPY --from=frontend /workspace/build/frontend/dist /

# Stage 3: Builder. Only what the static release build needs.
FROM alpine:3.25@sha256:69447917796609cfd4bc55d0e4989e311549510ca3c5ee4eb768e25dce5f78bc AS builder

RUN apk add --no-cache \
    boost-dev \
    ca-certificates \
    clang \
    cmake \
    g++ \
    git \
    linux-headers \
    ninja

WORKDIR /workspace
COPY . /workspace
COPY --from=frontend /workspace/build/frontend/dist /workspace/frontend-dist

# The dependency downloads (FetchContent) go to a BuildKit cache folder, so a rebuild after a
# source change does not download them again. COPY above changes with every source change.
RUN --mount=type=cache,target=/deps \
    for wait_seconds in 30 90 0; do \
        CC=clang CXX=clang++ cmake -B build -G Ninja -S . -DCMAKE_BUILD_TYPE=Release \
            -DTAXBROKER_STATIC=ON -DTAXBROKER_BUILD_TESTS=OFF \
            -DTAXBROKER_FRONTEND_DIR=/workspace/frontend-dist -DFETCHCONTENT_BASE_DIR=/deps && \
            break; \
        [ "$wait_seconds" -gt 0 ] || exit 1; \
        echo "Configure failed, maybe a dependency download. Retrying in $wait_seconds s..."; \
        sleep "$wait_seconds"; \
    done && \
    cmake --build build --target taxbroker taxbroker_server -j$(nproc) && \
    strip build/src/taxbroker build/src/taxbroker_server

# Stage 3b: Release tests. The unit and integration tests on a Release build with the options of
# the builder (Release, hardening flags, the real frontend embedded, the two programs linked
# `-static-pie`), so the optimized code is tested, not only the Debug build. Nothing from this
# stage is shipped: the image only has to build, and the step fails when a test fails. libxml2-dev
# is for the XSD validation tests, as in the dev image. `scripts/build.sh release-tests` builds it.
FROM alpine:3.25@sha256:69447917796609cfd4bc55d0e4989e311549510ca3c5ee4eb768e25dce5f78bc AS release-tests

RUN apk add --no-cache \
    boost-dev \
    ca-certificates \
    clang \
    cmake \
    g++ \
    git \
    libxml2-dev \
    linux-headers \
    ninja

WORKDIR /workspace
COPY . /workspace
COPY --from=frontend /workspace/build/frontend/dist /workspace/frontend-dist

# The same /deps cache as the builder (the dependency sources are the same). A test that blocks
# must fail by itself: the ctest timeout is 120 s per test.
RUN --mount=type=cache,target=/deps \
    for wait_seconds in 30 90 0; do \
        CC=clang CXX=clang++ cmake -B build -G Ninja -S . -DCMAKE_BUILD_TYPE=Release \
            -DTAXBROKER_STATIC=ON -DTAXBROKER_BUILD_TESTS=ON \
            -DTAXBROKER_FRONTEND_DIR=/workspace/frontend-dist -DFETCHCONTENT_BASE_DIR=/deps && \
            break; \
        [ "$wait_seconds" -gt 0 ] || exit 1; \
        echo "Configure failed, maybe a dependency download. Retrying in $wait_seconds s..."; \
        sleep "$wait_seconds"; \
    done && \
    cmake --build build --target taxbroker_unit_tests taxbroker_integration_tests \
        taxbroker_parse_mode_tests taxbroker taxbroker_server -j$(nproc) && \
    ctest --test-dir build -L '^(unit|integration)$' --output-on-failure --no-tests=error \
        --timeout 120

# Stage 4: Production
FROM alpine:3.25@sha256:69447917796609cfd4bc55d0e4989e311549510ca3c5ee4eb768e25dce5f78bc AS prod
# The executables are static, so no runtime libraries are needed.
RUN apk add --no-cache ca-certificates && \
    addgroup -S app && adduser -S app -G app && \
    mkdir -p /app /var/log/taxbroker /var/lib/taxbroker && \
    chown -R app:app /app /var/log/taxbroker /var/lib/taxbroker

WORKDIR /app
COPY --from=builder --chown=app:app /workspace/build/src/taxbroker_server /app/taxbroker_server
COPY --from=builder --chown=app:app /workspace/build/src/taxbroker /app/taxbroker
# The static executables contain third-party code; its licences ship next to them. The notices
# name the Alpine versions of musl, the GCC runtime and Boost: update them with an Alpine upgrade.
COPY --from=builder --chown=app:app \
    /workspace/LICENSE /workspace/THIRD_PARTY_NOTICES.txt /app/
# The SBOM of these programs (the libraries inside them), written by the CMake configure.
COPY --from=builder --chown=app:app /workspace/build/taxbroker.cdx.json /app/taxbroker.cdx.json

USER app

EXPOSE 8080
CMD ["./taxbroker_server"]

# Stage 5: Linux packages (x86-64 or arm64, whichever CPU builds the image). The two static
# binaries of the builder, the packaging files and the
# tools that make the tar.gz, the .deb and the AppImage (`packaging/linux/make_packages.sh`, run
# by `scripts/package.sh`). `dpkg` gives dpkg-deb, `squashfs-tools` the image of the AppImage,
# `desktop-file-utils` the check of the menu entry and `imagemagick` the PNG icon.
FROM alpine:3.25@sha256:69447917796609cfd4bc55d0e4989e311549510ca3c5ee4eb768e25dce5f78bc AS package

RUN apk add --no-cache \
    bash \
    ca-certificates \
    coreutils \
    desktop-file-utils \
    dpkg \
    findutils \
    gzip \
    imagemagick \
    squashfs-tools \
    tar

# The AppImage runtime (type 2, release 20251108) is the first part of every AppImage. The file
# is the one of the CPU of this image (x86_64 or aarch64: the image is built on the CPU of its
# packages) and is checked by SHA-256 (the values are from the release assets when this was
# written; the release is a numbered tag, so the files do not change). The notices of its
# libraries are in packaging/linux/APPIMAGE_RUNTIME_NOTICES.txt. The download is tried up to three
# times.
RUN case "$(uname -m)" in \
        x86_64) runtime_cpu=x86_64; \
            runtime_sha=2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d ;; \
        aarch64) runtime_cpu=aarch64; \
            runtime_sha=00cbdfcf917cc6c0ff6d3347d59e0ca1f7f45a6df1a428a0d6d8a78664d87444 ;; \
        *) echo "Unsupported CPU: $(uname -m)" >&2; exit 1 ;; \
    esac && \
    for wait_seconds in 30 90 0; do \
        wget -q -O /tmp/runtime \
            "https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-$runtime_cpu" && \
            break; \
        [ "$wait_seconds" -gt 0 ] || exit 1; \
        echo "Runtime download failed. Retrying in $wait_seconds s..."; \
        sleep "$wait_seconds"; \
    done && \
    echo "$runtime_sha  /tmp/runtime" | sha256sum -c -

WORKDIR /package
COPY --from=builder /workspace/build/src/taxbroker /workspace/build/src/taxbroker_server /package/
COPY --from=builder /workspace/LICENSE /workspace/THIRD_PARTY_NOTICES.txt /package/
COPY --from=builder /workspace/build/taxbroker.cdx.json /package/taxbroker.cdx.json
COPY --from=builder /workspace/docs/assets/icon.png /package/icon.png
COPY --from=builder /workspace/packaging/linux /package/packaging
RUN mv /tmp/runtime /package/runtime

# The packages go to /out (a mounted folder); the time of every file is SOURCE_DATE_EPOCH.
CMD ["/package/packaging/make_packages.sh"]

# Stage 6: Browser tests. The development image plus Chromium, for the end-to-end tests of the
# frontend (frontend/e2e). It starts from the built taxbrokerreport-dev image (made
# by scripts/build.sh image, loaded in CI), so it never builds the dev stage again. Playwright's
# own browser builds need glibc, so the Alpine package is used.
FROM taxbrokerreport-dev AS e2e

RUN apk add --no-cache chromium

# Open Sans (from the Chromium package) has no ↑ ↓ ✕ of the file list buttons, so the pictures of
# scripts/screenshots.sh showed empty buttons. DejaVu Sans has them; Open Sans stays the page font
# and DejaVu Sans is only the fallback for a missing character.
RUN apk add --no-cache font-dejavu \
    && printf '%s\n' \
        '<?xml version="1.0"?>' \
        '<!DOCTYPE fontconfig SYSTEM "fonts.dtd">' \
        '<fontconfig>' \
        '  <alias><family>system-ui</family><prefer><family>Open Sans</family><family>DejaVu Sans</family></prefer></alias>' \
        '  <alias><family>sans-serif</family><prefer><family>Open Sans</family><family>DejaVu Sans</family></prefer></alias>' \
        '</fontconfig>' > /etc/fonts/local.conf
