# PulseNet IoMT Health and Recovery Monitor

This project contains a FastAPI backend, a React/Vite frontend, ESP32
integration, and two machine-learning inference pipelines:

- Fall detection from SisFall inertial data.
- Vital-sign anomaly detection from real BIDMC HR and SpO2 data.

## Canonical project layout

```text
backend/                         FastAPI API, database, inference, simulator
frontend/                        React/Vite web application
hardware/                        ESP32 sketch, serial bridge, wiring guide
ml/
  fall_model/                    Fall preprocessing, training, evaluation
  vitals_model/                  Vitals preprocessing, training, evaluation
  saved_models/                  Models used by backend/ml_inference.py
  test_models.py                 Inference smoke test
```

The raw SisFall and BIDMC datasets and generated training arrays are not
included in this repository. Obtain the datasets from their respective
authorized sources and place them in the paths expected by the preprocessing
scripts before retraining. The trained runtime models and threshold remain in
`ml/saved_models/`.

## Sensor and alert flow

The ESP32/MAX30102/temperature/MPU sensor setup sends real:

- Heart rate
- SpO2
- Temperature
- Acceleration
- Gyroscope or motion-derived status

The vitals Transformer model analyzes HR, SpO2, and temperature sequences.
The BIDMC dataset has no real temperature channel, so the temperature training
feature is generated reproducibly and is synthetic—not a measured clinical
temperature. The fall
TCN model analyzes 200-sample, 9-channel motion windows. Rule-based alerts
also monitor fixed clinical limits, motion context, resting abnormalities,
finger removal, and low SpO2.

The two models work independently and do not share an end-to-end combined
training target. Their outputs are combined in the alert decision layer:

- A fall prediction generates a fall alert.
- An abnormal vitals prediction generates a vitals-anomaly alert.
- When both predictions are true, the backend adds a
  `cross_modal_critical` alert.
- Motion status changes the interpretation of elevated heart rate.
- The explainable risk score combines motion, HR, SpO2, temperature, fall,
  and recent anomaly information.

This is separate-model ML with rule-based cross-modal fusion, not a
standalone combined neural fusion model.

The dashboard provides:

- Live HR, SpO2, temperature, and motion
- Motion-aware health risk score
- Rolling personal baselines
- Clinical threshold ranges
- Fall, vitals-anomaly, temperature, and motion alerts
- Patient, caregiver, medication, surgery, and recovery features

The vitals anomaly benchmark uses synthetic deterioration cases. It is not
clinically labeled validation and must not be presented as a medical diagnosis
system.

## Setup

Create `backend/.env` from `backend/.env.example`, then configure PostgreSQL
and the secrets on that machine. For LAN hardware access, add the dashboard's
LAN origin to `CORS_ORIGINS` and allow ports 8001 and 5173 through the host's
firewall for private networks only.

```powershell
# Terminal 1
cd backend
py -3.11 -m pip install -r requirements.txt
py -3.11 -m uvicorn main:app --host 0.0.0.0 --port 8001
```

```powershell
# Terminal 2
cd frontend
npm install
npm run dev -- --host 0.0.0.0
```

For hardware use, flash
[`hardware/esp32_vitals/esp32_vitals.ino`](./hardware/esp32_vitals/esp32_vitals.ino)
create a patient-bound token with `python backend/provision_device.py create <patient-id>`,
then provision its Wi-Fi, backend URL, patient ID, and token through the setup portal
described in [`hardware/esp32_vitals/README.md`](./hardware/esp32_vitals/README.md).

## Global deployment on Render

The root [`render.yaml`](./render.yaml) Blueprint defines an HTTPS API, a
globally distributed static dashboard, and a private PostgreSQL database in
Singapore. The API plan is sized for TensorFlow model loading. The API and
database plans are paid; review Render's current pricing before creating these
resources. Do not select an expiring/free database for persistent monitoring
data.

1. Push the reviewed project to a GitHub repository you control, then create a
   Render Blueprint connected to that repository and select `render.yaml`.
   Review the resources and costs before confirming creation. If either
   `pulsenet-api` or `pulsenet-dashboard` is unavailable, update its name and
   the corresponding URLs in the Blueprint before deployment.
2. Wait for the database, API, and static site deployments. Verify
   `https://pulsenet-api.onrender.com/health` returns `{"status":"ok"}` and
   open `https://pulsenet-dashboard.onrender.com`. If you change service
   names/domains, update `CORS_ORIGINS` on the API and
   `VITE_API_BASE_URL` on the dashboard, then redeploy.
3. Keep `SEED_DEMO_DATA=false`. The Blueprint separately enables
   `SEED_SAMPLE_ACCOUNTS` to add three clearly labeled synthetic doctors and
   three synthetic patients. Their randomly generated passwords are stored
   only as hashes and are never displayed or logged; these accounts are for
   dashboard demonstration, not sign-in. Patient signup remains available on
   the site, while public signup cannot create clinician accounts. In the
   Render API Shell, run
   `python backend/provision_user.py <username> --name "<clinician name>"` to
   provision a clinician account securely.
4. Create a one-time device token for the selected patient with
   `python backend/provision_device.py create <patient-id>` in an environment
   configured for the backend database. Keep the token private.
5. Flash the updated ESP32 firmware and open Serial Monitor at 115200 baud.
   Send `U` to update the backend URL, patient ID, and token while preserving
   the device's saved Wi-Fi settings. Enter the HTTPS endpoint
   `https://pulsenet-api-jjxh.onrender.com/api/vitals` and the patient ID and
   token from the command output when prompted. Use `C` to open the Wi-Fi portal
   when Wi-Fi is not configured or needs changing; on an already-provisioned
   device, leaving its token field blank preserves the saved token. The device
   validates the HTTPS certificate; older firmware must be reflashed before it can use the cloud
   endpoint.

Patient uploads require a per-device token. Dashboard APIs and WebSockets
require user authentication, and live readings are scoped to the signed-in
patient (clinicians can view all patients). Never enable demo seeding, commit
tokens, publish credentials, or forward a local-LAN API to the internet.
Review privacy, informed consent, data-retention, and applicable healthcare
regulations before putting real patient data into a public cloud. This
prototype is not a medical diagnostic or emergency-monitoring service.

Keep raw datasets out of source-control when possible. The generated arrays
and scalers under `ml/fall_model/` and `ml/vitals_model/` are local training
artifacts; the `.keras` files and threshold under `ml/saved_models/` are the
runtime artifacts.

## Validation performed

The training run used these shapes (the generated arrays are not included):

| Pipeline | Dataset/artifact | Shape |
|---|---|---|
| Fall | Training windows | `(14948, 200, 9)` |
| Fall | Held-out windows | `(946, 200, 9)` |
| Fall | Runtime model input | `(None, 200, 9)` |
| Vitals | Sequences | `(23824, 30, 3)` |
| Vitals | Validation sequences | Patient-level held-out |
| Vitals | Runtime model input/output | `(None, 30, 3)` |

`python ml/test_models.py` successfully loads both runtime models and
produces the expected normal/anomalous and normal/fall smoke-test results.

### Verified metrics

- Fall, held-out unseen subjects:
  - Accuracy: `93.45%`
  - ROC-AUC: `97.80%`
  - Sensitivity: `87.40%`
  - Specificity: `97.38%`
  - False-alarm rate: `2.62%`
- Vitals, patient-level validation:
  - HR reconstruction fidelity: `99.15%`
  - SpO2 reconstruction fidelity: `99.98%`
  - Synthetic-temperature reconstruction fidelity: `100.00%`
  - Average clinical tolerance fidelity: `99.71%`
  - Synthetic anomaly sensitivity: `100.00%`
  - Normal specificity: `95.94%`

The vitals sensitivity and specificity are benchmarked against synthetic
deterioration cases, not clinically labeled anomaly events.

## Important limitations

1. The fall model now uses the exact production format: 200 timesteps and
   nine channels. The retraining pipeline creates this format directly.
2. The fall evaluation has a held-out-subject dataset, which is preferable
   to a random window split. Do not report the random split in the legacy
   `train.py` as the final generalization score.
3. The vitals anomaly model is trained on HR, SpO2, and a reproducibly
   generated synthetic temperature feature. It does not validate real clinical
   temperature anomalies. Real LM35/skin-temperature measurements remain used
   by the rule-based alerts and dashboard.
4. Demo users are intended for local development only. Configure secrets
   through environment variables, use the hashed-password flow, restrict
   CORS, and remove demo seed data before deployment.
5. Cloud device uploads require unique provisioned device credentials and
   HTTPS. Create and revoke credentials using the scripts described above.

## Model smoke test

```powershell
python ml/test_models.py
```
