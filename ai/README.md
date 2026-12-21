# Marine IoT | Water quality forecasting and anomaly review

**When does a turbidity reading of 19 FNU deserve attention?** At the same coastal station, the answer changed within six weeks. A forecast made three hours earlier gives each measurement context.

| East Bay Surface, 2023 (fixed EST) | Observed | 3 h forecast | Expected band | Decision |
|---|---:|---:|---:|---|
| 12 Jan, 22:00 | 19.0 FNU | 5.06 | 3.23–6.89 | Open a review |
| 27 Feb, 18:30 | 19.0 FNU | 18.99 | 13.66–24.32 | Within the band |

Both readings passed the measurement checks. On 12 January, a second strong deviation at 22:30 sustained the review. At 00:30 on 13 January, two consecutive readings inside their respective bands closed it. The system can explain **why a reading is unusual**. Establishing its physical cause requires additional evidence.

## Why we split the work across two semesters

For the **Basics of IoT final**, we wanted an instructor to be able to replay the same incident, inspect the prediction issued before it happened and verify why a warning appeared or cleared. We chose a fixed model and a local archive so the demonstration is reproducible without a live weather feed or a field incident on presentation day.

For the **graduation thesis**, the question changes. Can the system adapt to a new site, delayed packets and seasonal changes while still noticing a slowly failing sensor? We kept experimental work separate from the release so each change can be compared against the same baseline.

![Monitoring view showing turbidity at 19.0 FNU, the earlier forecast, its expected band and the review decision](final-demo/screenshots/02_anomaly.png)

## Run the demo

From the repository root, with Python 3.10 or later installed, run

```bash
cd ai/final-demo
python app.py
```

On Windows, [start_demo.bat](final-demo/start_demo.bat) starts the same application. Open [localhost:8765](http://127.0.0.1:8765/) if the browser does not open automatically. The replay uses the Python standard library and runs offline.

- Select **Unusual change**, then click **Step +30m** twice to reach the January reading. Step once more to see persistence and four more times to see closure.
- Select **Data reliability** and step twice. At 11:30 on 6 February, all four observations are missing. The plot preserves the gap and identifies the age of the value used for forecasting.
- Open **Analytics** to compare forecast error with a baseline. Window statistics stop at the replay clock. The separate full-year benchmark covers all of 2023.
- For a focused walkthrough of the January incident, open [Event Review](design-preview/event-review.html) locally in a browser. It runs independently of the dashboard.

**Deployment boundary.** The physical project uses ESP32 sensor nodes and LoRa communication. This Python dashboard replays archived measurements and forecasts computed in advance. It runs the event logic on that history and reveals only decisions available at the selected time. Live gateway inference and on-device TinyML remain separate engineering work.

## How a measurement becomes a decision

1. **Check the input.** Each channel receives a status of `VALID`, `SUSPECT`, `INVALID` or `MISSING`. Checks cover invalid codes, rapid changes and long flat runs. For missing or highly suspect input, the last usable reading may support forecasts for at most 60 minutes. It never replaces an observed value on the chart. A valid reading says nothing about water safety.
2. **Forecast each channel.** Quality-controlled persistence (E1) carries the last usable value forward. Three trained histogram gradient boosting regressors (HGB) learn from the four channels' past values, changes, rolling statistics and data availability. Temperature also uses time of day and time of year.
3. **Compare at the target time.** At 22:00 the detector compares the observation with the forecast issued at 19:00. For each channel and horizon, the band uses the 90th percentile of the last 336 completed, valid absolute errors, with at least 48 required. Its width can adapt while model weights stay fixed.
4. **Track the evidence.** A reliable band exit starts a watch unless a stronger review already covers it. A review requires a band exit and a robust absolute residual score of at least 6. This score uses the median and median absolute deviation of recent errors over the preceding 24 hours. A rapid-change flag can trigger review alongside a quality warning. Persistence requires two consecutive strong deviations in the same direction with a valid latest reading. Two reliable in-band readings establish statistical recovery. Missing evidence can leave an episode inconclusive.

**Priority** keeps every review and quality episode. A watch enters this view once it lasts three samples, the absolute error reaches the full band width, or another reliable channel simultaneously leaves its own band. The 2023 default view contains 1,921 of 3,067 episodes, including all 202 reviews and 52 quality episodes. **All signals** keeps the full history. The 37.4% reduction measures list volume. False-alarm rates require independently labelled events.

## Data and forecast performance

The source is [NOAA NERRS System-wide Monitoring Program](https://doi.org/10.25921/vw8a-8031), East Bay Surface (APAESWQ), Apalachicola Bay, Florida. The demo selects the on-hour and half-hour observations from the 15-minute record without averaging. Dates use fixed UTC−05:00.

| Local period | 30 min time steps | Use |
|---|---:|---|
| 2021–2022 | 35,040 | Train fixed models. Exclude targets crossing into 2023. |
| 2023 | 17,520 | Development, model selection and historical replay |
| 2024 | Held out | Reserved for evaluation after model and threshold decisions are frozen |

Retrospective station quality flags define channel-specific QC0 training and evaluation targets. They are excluded from prediction inputs. The table compares **mean absolute error (MAE)** on matched three-hour targets. Lower is better. The 2023 data informed selection, so these are development results.

| Channel | 3 h method | E1 MAE | Selected MAE | Error reduction | Paired targets |
|---|---|---:|---:|---:|---:|
| Temperature (°C) | HGB, 6 h history + calendar | 0.4108 | **0.3407** | 17.05% | 17,505 |
| Salinity (PSU) | E1 | 0.9285 | 0.9285 | Same method | 17,505 |
| pH | HGB, 24 h history | 0.1749 | **0.1594** | 8.85% | 17,352 |
| Turbidity (FNU) | HGB, 24 h history | 3.3580 | **3.0605** | 8.86% | 16,538 |

All four 30-minute forecasts use E1. More complex candidates did not improve consistently enough to replace it. Percentages use unrounded errors. Forecast error and anomaly detection measure different tasks.

## Experiments that shaped the design

The earlier research trials used their own training schedules. The table above comes from the fixed demo models.

| Question | Experiment and finding | Decision |
|---|---|---|
| Which methods earn their complexity? | Stage 03 compared 13 configurations across four chronological quarters, four channels and two horizons. The logs contain **3,641,248 forecast records**, including 320 abstentions. These are repeated evaluations of the same underlying observations. | Compare against E1 by channel and horizon. Examine MAE, large errors, coverage and quarterly consistency. |
| Does a neural network help? | Small LSTM and Transformer models trained for three epochs per fold. In the earlier 15-minute study, three-hour turbidity MAE was 3.3893 for LSTM, 3.2109 for Transformer and 3.0149 for HGB with 24 h history. The study also tested seasonal persistence and an ensemble. | Keep HGB for this release. The small training budget leaves larger models an open research question. |
| How much does input quality matter? | In a separate three-hour pH audit using the 15-minute archive, one invalid `-99` input contributed 84.15% of raw persistence's squared error across 34,681 eligible pairs. That timestamp falls outside the demo's sampling grid. | Validate measurements before feature generation. Preserve the original record. |
| Is external weather worth the dependency? | In the 30-minute experiment, temperature MAE fell from 0.34069°C with calendar inputs to 0.33678°C with weather at an assumed 15-minute delay. Actual delivery times were unavailable. | Keep the demo independent of a weather feed. Revisit weather as context for events. |
| How often should a buoy sample? | Stage 03.1 ran **132 HGB fits** across the 15-minute grid and two 30-minute offsets. On the chosen grid, the largest increase in paired MAE across eight outputs was 0.08%. A controlled detector experiment matched 35/54 injected events at 15 minutes and 30/54 at 30 minutes. Median delay rose from 15 to 30 minutes. | Pilot 48 scheduled transmissions per day instead of 96. Test faster sampling when brief excursions matter. Battery savings remain unmeasured. |

## Thesis plan and decision criteria

**Prototyped separately.** The experimental runtime tested late arrivals, duplicate packets, conflicting payloads and restart. The thesis integration will use both measurement and arrival times. Delayed readings should fill historical chart gaps and inform future decisions only after arrival. Issued forecasts and past alerts must remain unchanged.

**Deliberately deferred.** An early model-update experiment evaluated ten bias corrections on historical data. None earned promotion. A simulated run exercised switching and rollback. We kept the demo models fixed. Before enabling automatic updates, a candidate must outperform the current model on subsequent observations without increasing missed events or masking sustained faults. Faster sampling will be judged on detection delay, short-event recall and measured energy use.

**Open research problem.** Early drift trials missed the required detection window. Calibration records, independent reference measurements and observations from nearby buoys will help test whether the system can distinguish sensor degradation from environmental change. The study will also assess whether weather adds useful context during events.

**Independent validation.** Freeze model and alert decisions before opening 2024. Assess transfer to the deployment site separately. Use labelled field events to measure detection, false alarms and attribution.

## Verification and implementation

From `ai/final-demo/`, run `python -m unittest discover -s tests`. The release passed 28 tests, including checks for temporal leakage, missing readings, incident recovery and the unfiltered archive. A separate rebuild reproduced both the trained model and replay file hashes. Browser checks covered the demo scenes, delayed responses, retry and reset.

| Component | Source |
|---|---|
| Data checks, features and training | [Data](final-demo/marine/data.py) · [Quality](final-demo/marine/quality.py) · [Features](final-demo/marine/features.py) · [Build](final-demo/build_demo.py) |
| Decisions and dashboard | [Reviews](final-demo/marine/lifecycle.py) · [Band watches](final-demo/marine/bandwatch.py) · [Replay API](final-demo/app.py) |
| Evidence and reproduction | [Fixed-model metrics](final-demo/data/build_verification.json) · [Tests](final-demo/tests/) · [Training dependencies](final-demo/requirements-train.txt) · [Configuration](final-demo/config.json) |

### Optional rebuild

The matching NERRS development archive and earlier research logs are separate from this demo. The loader checks the archive against the SHA-256 in `config.json`. Running the dashboard only requires the packaged replay.

Use a disposable copy of `ai/final-demo/` and an isolated Python environment for a rebuild. The build replaces the training artifacts. Run the causality check only on a model you generated yourself, since it loads a serialized Python object.

```bash
python -m pip install -r requirements-train.txt
python build_demo.py /path/to/NERRS_development_2021_2023.zip
python tests/verify_causality.py /path/to/NERRS_development_2021_2023.zip
```
