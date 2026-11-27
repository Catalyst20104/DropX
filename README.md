# DropX

DropX is a temporary media-sharing application built with C++20, Drogon, React, TypeScript, Vite, SQLite for local development, and PostgreSQL migrations for production deployment.

## Run locally

### macOS dependencies

```sh
brew install cmake drogon openssl sqlite
```

PostgreSQL and Redis are optional for local SQLite development. Docker is optional for the full compose stack.

### Build and run

```sh
cd '/Users/utkarsh/Documents/Utkarsh /projects/DropX'
cmake -S . -B build
cmake --build build
mkdir -p storage/uploads
./build/backend/dropx_server
```

Open the React development app:

```sh
cd frontend
npm install
npm run dev
```

- App: http://localhost:5173
- API: http://localhost:8080
- Health: http://localhost:8080/api/v1/health

The React production build is available in `frontend/dist`.

### Docker Compose

Copy `.env.example` to `.env`, then run:

```sh
docker compose up --build
```

Docker on macOS requires Docker Desktop or another Docker-compatible runtime.

## API

- `POST /api/v1/auth/register`
- `POST /api/v1/auth/login`
- `GET /api/v1/files`
- `POST /api/v1/files/upload`
- `GET /api/v1/files/{id}`
- `GET /api/v1/files/{id}/download`
- `POST /api/v1/files/{id}/shares`
- `GET /api/v1/public/shares/{token}`
- `GET /api/v1/public/shares/{token}/download`

## Current implementation notes

- Local development uses streaming-aware filesystem storage and SQLite metadata.
- Production PostgreSQL schema migrations are included, but the backend currently requires SQLite in local mode.
- Share tokens are random and stored only as SHA-256 hashes.
- Password/auth hardening and PostgreSQL repository integration remain production follow-up work.
- Docker Compose includes PostgreSQL and Redis and is ready for expansion.

## Media features

- Server-side MIME signature and extension detection.
- PDF preview, image preview, audio/video playback, and thumbnails.
- HTTP Range streaming for seeking (`206 Partial Content`).
- `ffprobe` media metadata extraction and `ffmpeg` thumbnail generation.
- Upload expirations: 1 hour, 6 hours, 24 hours, 7 days, or a configured share duration.
- Server-side download limits and view-one enforcement.
- Immediate expiry enforcement and a 30-second background cleanup worker.

Install media tools with `brew install ffmpeg` on macOS.
