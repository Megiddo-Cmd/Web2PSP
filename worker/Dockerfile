FROM pspdev/pspdev@sha256:197b0f4e483ad9d1a24cf43a1656d2bd19ab372666421d181c37d2b5fbb0b945

RUN apk add --no-cache python3 py3-pillow nodejs npm
WORKDIR /opt/web2psp-precompile-tools
COPY package.json package-lock.json ./
RUN npm ci --ignore-scripts --no-audit --no-fund

ENV WEB2PSP_PRECOMPILER_MODULES=/opt/web2psp-precompile-tools/node_modules
ENV PSPDEV=/usr/local/pspdev
ENV PATH=/usr/local/pspdev/bin:/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin
WORKDIR /work
