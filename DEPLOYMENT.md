# PulseNet Cloud Deployment

## 1. GitHub

Create or use the `IoMT_Minor` repository under GitHub user `krisha195`, then push this project:

```powershell
git init
git remote add origin https://github.com/krisha195/IoMT_Minor.git
git add .
git commit -m "Prepare PulseNet for cloud deployment"
git branch -M main
git push -u origin main
```

Do not commit `backend/.env`, database passwords, `SECRET_KEY`, or `DEVICE_TOKEN`.

## 2. Render PostgreSQL

The existing database is `pulsenet-db`. Its Internal Database URL is wired to the backend as `DATABASE_URL`. The current Free plan expires on December 29, 2026; upgrade the database in Render if data must persist beyond that date.

## 3. Render Backend

The existing backend service is `pulsenet-backend`:

- Root directory: `backend`
- Build command: `pip install -r requirements.txt`
- Start command: `uvicorn main:app --host 0.0.0.0 --port $PORT`
- Health check: `/health`

Environment variables:

| Name | Value |
|---|---|
| `DATABASE_URL` | Render PostgreSQL connection URL |
| `SECRET_KEY` | A long random secret |
| `DEVICE_TOKEN` | A separate long random token for the ESP32 |
| `CORS_ORIGINS` | `https://pulsenet-dashboard.onrender.com` |
| `SEED_DEMO_DATA` | `false` |

The existing public backend URL is `https://pulsenet-api-jjxh.onrender.com`.

## 4. Render Frontend

The existing static site is `pulsenet-dashboard`:

- Root directory: `frontend`
- Build command: `npm ci && npm run build`
- Publish directory: `dist`
- Environment variable: `VITE_API_URL=https://pulsenet-api-jjxh.onrender.com`

Add the SPA rewrite route:

- Source: `/*`
- Destination: `/index.html`

The existing public frontend URL is `https://pulsenet-dashboard.onrender.com`.

If service URLs change, update `CORS_ORIGINS` on the backend and `VITE_API_URL` on the frontend.

## 5. ESP32 Configuration

Connect the ESP32 to COM3 and open the Serial Monitor at 115200 baud. Configure it once over serial:

```text
WIFI your-network-name your-network-password
SET PATIENT 241
SET URL https://pulsenet-api-jjxh.onrender.com/api/vitals
SET TOKEN replace-with-the-render-device-token
```

Commands are stored in ESP32 non-volatile memory. Changing networks only requires another `WIFI` command; the public backend URL does not change.

The firmware uses the ESP32 core's HTTPS certificate bundle, NTP timestamps, automatic Wi-Fi reconnect, request timeouts, and a device token header. The Free backend sleeps during inactivity and can take 50 seconds or more to wake; paid compute keeps it always on.

Compile/upload with the DOIT ESP32 DEVKIT V1 profile.

## 6. Verification

1. Open `/health` on the backend.
2. Open `/docs` on the backend.
3. POST a sensor packet to `/api/vitals` with `X-Device-Token`.
4. Confirm the row appears in PostgreSQL.
5. Log in to the public frontend and confirm the patient dashboard shows the live reading.
6. Restart the backend and confirm the reading remains in PostgreSQL.
7. Move the ESP32 to another network and confirm it still uploads to the same public URL.
