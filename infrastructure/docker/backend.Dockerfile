FROM debian:bookworm-slim AS build
RUN apt-get update && apt-get install -y build-essential cmake libdrogon-dev libssl-dev libsqlite3-dev && rm -rf /var/lib/apt/lists/*
WORKDIR /src
COPY . .
RUN cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j

FROM debian:bookworm-slim
RUN apt-get update && apt-get install -y libsqlite3-0 libssl3 ca-certificates && rm -rf /var/lib/apt/lists/*
WORKDIR /app
COPY --from=build /src/build/backend/dropx_server ./dropx_server
COPY frontend ./frontend
RUN mkdir -p /var/lib/dropx/uploads
EXPOSE 8080
CMD ["./dropx_server"]
