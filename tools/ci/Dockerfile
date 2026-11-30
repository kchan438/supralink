FROM golang:1.27.4 AS go
FROM ubuntu:24.04
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    binutils ca-certificates clang-18 curl git libicu74 libkrb5-3 lld-18 python3-pil unzip \
    && rm -rf /var/lib/apt/lists/*
COPY --from=go /usr/local/go /usr/local/go
ENV PATH="/usr/local/go/bin:${PATH}" \
    STAGED_ROOT=/opt/supralink-inputs SUPRALINK_LOCAL_INPUTS=/opt/supralink-inputs/local-inputs \
    IDRIVE_QNX_CLANG=clang-18 IDRIVE_QNX_LD=ld.lld-18
RUN ln -s /usr/bin/clang-18 /usr/local/bin/cc \
    && echo 'int main(void) { return 0; }' | cc -x c - -o /tmp/check-cc \
    && /tmp/check-cc && rm /tmp/check-cc \
    && install -d -o ubuntu -g ubuntu /home/ubuntu/runner
USER ubuntu
WORKDIR /home/ubuntu/runner
RUN curl -fsSLo /tmp/runner.tar.gz https://github.com/actions/runner/releases/download/v2.338.2/actions-runner-linux-x64-2.338.2.tar.gz \
    && echo 'baebf204307bac6193480852732f0aba2ae97b6c5597c244f4d5558390147c40  /tmp/runner.tar.gz' | sha256sum -c - \
    && tar xzf /tmp/runner.tar.gz && rm /tmp/runner.tar.gz
CMD ["./run.sh"]
