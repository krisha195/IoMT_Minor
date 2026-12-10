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

In Render, create a PostgreSQL database. Copy its **Internal Database URL** if the service is in the same Render region, or the External Database URL for cross-service access.

Set the database as `DATABASE_URL` on the backend service.

## 3. Render Backend

Create a Blueprint from the repository and `render.yaml`, or create a Python Web Service manually:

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
| `CORS_ORIGINS` | `https://pulsenet-frontend.onrender.com` |
| `SEED_DEMO_DATA` | `false` |

The intended public backend URL is `https://pulsenet-backend.onrender.com`.

## 4. Render Frontend

Create a Static Site:

- Root directory: `frontend`
- Build command: `npm ci && npm run build`
- Publish directory: `dist`
- Environment variable: `VITE_API_URL=https://pulsenet-backend.onrender.com`

Add the SPA rewrite route:

- Source: `/*`
- Destination: `/index.html`

The intended public frontend URL is `https://pulsenet-frontend.onrender.com`.

After both services receive their actual Render URLs, update `CORS_ORIGINS` on the backend and `VITE_API_URL` on the frontend if the names differ.

## 5. ESP32 Configuration

Connect the ESP32 to COM3 and open the Serial Monitor at 115200 baud. Configure it once over serial:

```text
WIFI your-network-name your-network-password
SET PATIENT 241
SET URL https://pulsenet-backend.onrender.com/api/vitals
SET TOKEN replace-with-the-render-device-token
```

Commands are stored in ESP32 non-volatile memory. Changing networks only requires another `WIFI` command; the public backend URL does not change.

The firmware uses HTTPS certificate-bundle validation, NTP timestamps, automatic Wi-Fi reconnect, request timeouts, and a device token header.

Compile/upload with the DOIT ESP32 DEVKIT V1 profile.

## 6. Verification

1. Open `/health` on the backend.
2. Open `/docs` on the backend.
3. POST a sensor packet to `/api/vitals` with `X-Device-Token`.
4. Confirm the row appears in PostgreSQL.
5. Log in to the public frontend and confirm the patient dashboard shows the live reading.
6. Restart the backend and confirm the reading remains in PostgreSQL.
7. Move the ESP32 to another network and confirm it still uploads to the same public URL.
