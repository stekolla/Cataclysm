FROM emscripten/emsdk:6.0.8

ARG PLAYWRIGHT_VERSION=1.64.1

ENV DEBIAN_FRONTEND=noninteractive \
    EMSDK=/emsdk \
    HOME=/tmp \
    CCACHE_DIR=/tmp/cata-cache/ccache \
    CCACHE_MAXSIZE=32G \
    CCACHE_COMPILERCHECK=content \
    PLAYWRIGHT_BROWSERS_PATH=/opt/playwright-browsers \
    CHROME_BIN=/usr/local/bin/cata-chromium

RUN apt-get update \
    && apt-get install -y --no-install-recommends \
        build-essential \
        ca-certificates \
        ccache \
        cmake \
        curl \
        git \
        gnupg \
        libsqlite3-dev \
        ninja-build \
        python3 \
        python3-websocket \
        g++-14 \
        zlib1g-dev \
    && rm -rf /var/lib/apt/lists/*

RUN curl -fsSL https://apt.llvm.org/llvm-snapshot.gpg.key \
        | gpg --dearmor -o /usr/share/keyrings/llvm-archive-keyring.gpg \
    && echo "deb [signed-by=/usr/share/keyrings/llvm-archive-keyring.gpg] https://apt.llvm.org/noble/ llvm-toolchain-noble-22 main" \
        > /etc/apt/sources.list.d/llvm.list \
    && apt-get update \
    && apt-get install -y --no-install-recommends clang-22 \
    && rm -rf /var/lib/apt/lists/*

RUN npm install --global "playwright@${PLAYWRIGHT_VERSION}" \
    && playwright install --with-deps chromium \
    && chrome_path="$(find "${PLAYWRIGHT_BROWSERS_PATH}" -type f -name chrome -print -quit)" \
    && test -n "${chrome_path}" \
    && ln -s "${chrome_path}" "${CHROME_BIN}" \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /workspace

RUN git config --system --add safe.directory /workspace

RUN case "$(dpkg --print-architecture)" in \
        amd64) arch=x86_64; digest=1813750ef592c5350ca79c88f98b2c0876d05c826dc7156245256d4255c1ad17 ;; \
        arm64) arch=aarch64; digest=ff21aa2a005b324c8dfbdf13cd2f469fb6728b27dacded82635824ecd12e3b35 ;; \
        *) echo "Unsupported Oxipng architecture" >&2; exit 1 ;; \
    esac \
    && release="oxipng-10.2.1-${arch}-unknown-linux-musl" \
    && curl -fsSL "https://github.com/oxipng/oxipng/releases/download/v10.2.1/${release}.tar.gz" -o /tmp/oxipng.tar.gz \
    && echo "${digest}  /tmp/oxipng.tar.gz" | sha256sum --check \
    && tar -xzf /tmp/oxipng.tar.gz -C /usr/local/bin --strip-components=1 "${release}/oxipng" \
    && rm /tmp/oxipng.tar.gz \
    && oxipng --version
