use std::collections::BTreeMap;
use std::path::{Path, PathBuf};
use std::time::Duration;

use rusqlite::{params, Connection, OptionalExtension, Row};
use serde::Serialize;

use crate::overview::{HistoryOverview, OverviewBuilder, Reading};
use crate::telemetry::{TelemetryRow, LABELS, SUMMARY_FIELDS};

const COLUMNS: [(&str, &str); 25] = [
    ("ts", "REAL NOT NULL"),
    ("source", "TEXT NOT NULL"),
    ("temperature", "REAL"),
    ("humidity", "REAL"),
    ("light", "REAL"),
    ("mq2", "REAL"),
    ("sg", "REAL"),
    ("sd", "REAL"),
    ("st", "REAL"),
    ("sh", "REAL"),
    ("sv", "REAL"),
    ("wrs", "REAL"),
    ("device_status", "TEXT"),
    ("led", "TEXT"),
    ("vent", "TEXT"),
    ("servo_angle", "INTEGER"),
    ("fan", "INTEGER"),
    ("mode", "TEXT"),
    ("prediction", "TEXT"),
    ("confidence", "REAL"),
    ("probabilities", "TEXT"),
    ("label", "TEXT"),
    ("inference", "TEXT"),
    ("engine", "TEXT"),
    ("device_model", "TEXT"),
];

#[derive(Debug, Clone, Serialize)]
pub struct FieldStats {
    pub min: f64,
    pub mean: f64,
    pub max: f64,
}

#[derive(Debug, Clone, Default)]
pub struct Accumulator {
    range: Option<(f64, f64)>,
    sum: f64,
    count: usize,
}

impl Accumulator {
    pub fn add(&mut self, value: Option<f64>) {
        let Some(v) = value.filter(|v| v.is_finite()) else { return };
        let (min, max) = self.range.unwrap_or((v, v));
        self.range = Some((min.min(v), max.max(v)));
        self.sum += v;
        self.count += 1;
    }

    pub fn stats(&self) -> Option<FieldStats> {
        let (min, max) = self.range?;
        Some(FieldStats {
            min: round1(min),
            mean: round1(self.sum / self.count as f64),
            max: round1(max),
        })
    }
}

#[derive(Debug, Clone, Serialize)]
pub struct HistorySummary {
    pub readings: usize,
    pub fields: BTreeMap<String, FieldStats>,
    pub predictions: BTreeMap<String, usize>,
}

#[derive(Debug, Clone)]
pub struct Db {
    path: PathBuf,
}

impl Db {
    pub fn open(path: &Path) -> rusqlite::Result<Self> {
        if let Some(parent) = path.parent() {
            let _ = std::fs::create_dir_all(parent);
        }
        let db = Self {
            path: path.to_path_buf(),
        };
        let conn = db.connect()?;
        conn.pragma_update(None, "journal_mode", "WAL")?;
        let cols_sql = COLUMNS
            .iter()
            .map(|(n, k)| format!("{n} {k}"))
            .collect::<Vec<_>>()
            .join(", ");
        conn.execute(
            &format!("CREATE TABLE IF NOT EXISTS telemetry (id INTEGER PRIMARY KEY, {cols_sql})"),
            [],
        )?;

        let mut existing = Vec::new();
        {
            let mut stmt = conn.prepare("PRAGMA table_info(telemetry)")?;
            let rows = stmt.query_map([], |r| r.get::<_, String>(1))?;
            for r in rows {
                existing.push(r?);
            }
        }
        for (name, kind) in COLUMNS {
            if !existing.iter().any(|c| c == name) {
                conn.execute(&format!("ALTER TABLE telemetry ADD COLUMN {name} {kind}"), [])?;
            }
        }
        conn.execute(
            "CREATE INDEX IF NOT EXISTS telemetry_ts ON telemetry (ts)",
            [],
        )?;
        Ok(db)
    }

    fn connect(&self) -> rusqlite::Result<Connection> {
        let conn = Connection::open(&self.path)?;
        conn.busy_timeout(Duration::from_secs(10))?;
        Ok(conn)
    }

    pub fn insert(&self, row: &TelemetryRow) -> rusqlite::Result<i64> {
        let conn = self.connect()?;
        let probs_json = row
            .probabilities
            .as_ref()
            .and_then(|m| serde_json::to_string(m).ok());
        conn.execute(
            "INSERT INTO telemetry (
                ts, source, temperature, humidity, light, mq2, sg, sd, st, sh, sv, wrs,
                device_status, led, vent, servo_angle, fan, mode,
                prediction, confidence, probabilities, label, inference, engine, device_model
            ) VALUES (
                ?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, ?12,
                ?13, ?14, ?15, ?16, ?17, ?18,
                ?19, ?20, ?21, ?22, ?23, ?24, ?25
            )",
            params![
                row.ts,
                row.source,
                row.temperature,
                row.humidity,
                row.light,
                row.mq2,
                row.sg,
                row.sd,
                row.st,
                row.sh,
                row.sv,
                row.wrs,
                row.device_status,
                row.led,
                row.vent,
                row.servo_angle,
                row.fan,
                row.mode,
                row.prediction,
                row.confidence,
                probs_json,
                row.label,
                row.inference,
                row.engine,
                row.device_model,
            ],
        )?;
        Ok(conn.last_insert_rowid())
    }

    pub fn latest(&self, source: Option<&str>) -> rusqlite::Result<Option<TelemetryRow>> {
        let conn = self.connect()?;
        if let Some(src) = source {
            conn.query_row(
                "SELECT id, ts, source, temperature, humidity, light, mq2, sg, sd, st, sh, sv, wrs,
                        device_status, led, vent, servo_angle, fan, mode,
                        prediction, confidence, probabilities, label, inference, engine, device_model
                 FROM telemetry WHERE source = ?1 ORDER BY ts DESC LIMIT 1",
                params![src],
                map_row,
            )
            .optional()
        } else {
            conn.query_row(
                "SELECT id, ts, source, temperature, humidity, light, mq2, sg, sd, st, sh, sv, wrs,
                        device_status, led, vent, servo_angle, fan, mode,
                        prediction, confidence, probabilities, label, inference, engine, device_model
                 FROM telemetry ORDER BY ts DESC LIMIT 1",
                [],
                map_row,
            )
            .optional()
        }
    }

    pub fn history(
        &self,
        since_ts: f64,
        source: Option<&str>,
        limit: Option<usize>,
    ) -> rusqlite::Result<Vec<TelemetryRow>> {
        let conn = self.connect()?;
        let base_select = "SELECT id, ts, source, temperature, humidity, light, mq2, sg, sd, st, sh, sv, wrs,
                                  device_status, led, vent, servo_angle, fan, mode,
                                  prediction, confidence, probabilities, label, inference, engine, device_model
                           FROM telemetry WHERE ts >= ?1";
        let mut out = Vec::new();
        match (source, limit) {
            (Some(src), Some(lim)) => {
                let mut stmt = conn.prepare(&format!("{base_select} AND source = ?2 ORDER BY ts DESC LIMIT ?3"))?;
                let rows = stmt.query_map(params![since_ts, src, lim as i64], map_row)?;
                for r in rows {
                    out.push(r?);
                }
                out.reverse();
            }
            (Some(src), None) => {
                let mut stmt = conn.prepare(&format!("{base_select} AND source = ?2 ORDER BY ts ASC"))?;
                let rows = stmt.query_map(params![since_ts, src], map_row)?;
                for r in rows {
                    out.push(r?);
                }
            }
            (None, Some(lim)) => {
                let mut stmt = conn.prepare(&format!("{base_select} ORDER BY ts DESC LIMIT ?2"))?;
                let rows = stmt.query_map(params![since_ts, lim as i64], map_row)?;
                for r in rows {
                    out.push(r?);
                }
                out.reverse();
            }
            (None, None) => {
                let mut stmt = conn.prepare(&format!("{base_select} ORDER BY ts ASC"))?;
                let rows = stmt.query_map(params![since_ts], map_row)?;
                for r in rows {
                    out.push(r?);
                }
            }
        }
        Ok(out)
    }

    /// Streams the window through `OverviewBuilder`, so memory use does not grow with the range.
    pub fn history_overview(
        &self,
        from: f64,
        to: f64,
        source: Option<&str>,
        slot_s: f64,
    ) -> rusqlite::Result<HistoryOverview> {
        let conn = self.connect()?;
        let mut stmt = conn.prepare(
            "SELECT ts, prediction, temperature, humidity, mq2, sg FROM telemetry
             WHERE ts >= ?1 AND (?2 IS NULL OR source = ?2) ORDER BY ts ASC",
        )?;
        let mut rows = stmt.query(params![from, source])?;
        let mut builder = OverviewBuilder::new(from, to, slot_s);
        while let Some(r) = rows.next()? {
            let prediction = r.get_ref(1)?.as_str_or_null()?;
            builder.push(Reading {
                ts: r.get(0)?,
                level: prediction.and_then(|p| LABELS.iter().position(|l| *l == p)),
                values: [r.get(2)?, r.get(3)?, r.get(4)?, r.get(5)?],
            });
        }
        Ok(builder.finish())
    }

    pub fn label_counts(&self) -> rusqlite::Result<BTreeMap<String, usize>> {
        let conn = self.connect()?;
        let mut stmt = conn.prepare(
            "SELECT label, COUNT(*) FROM telemetry WHERE source = 'device' AND label IS NOT NULL GROUP BY label",
        )?;
        let mut out = BTreeMap::new();
        let rows = stmt.query_map([], |r| Ok((r.get::<_, String>(0)?, r.get::<_, i64>(1)?)))?;
        for r in rows {
            let (label, count) = r?;
            out.insert(label, count.max(0) as usize);
        }
        Ok(out)
    }

    /// Labelled rows from the real device only: simulated data never enters the training set.
    pub fn dataset_rows(&self) -> rusqlite::Result<Vec<TelemetryRow>> {
        let conn = self.connect()?;
        let mut stmt = conn.prepare(
            "SELECT id, ts, source, temperature, humidity, light, mq2, sg, sd, st, sh, sv, wrs,
                    device_status, led, vent, servo_angle, fan, mode,
                    prediction, confidence, probabilities, label, inference, engine, device_model
             FROM telemetry WHERE source = 'device' AND label IS NOT NULL ORDER BY ts ASC",
        )?;
        let mut out = Vec::new();
        let rows = stmt.query_map([], map_row)?;
        for r in rows {
            out.push(r?);
        }
        Ok(out)
    }

    pub fn clear_label(&self, label: &str) -> rusqlite::Result<usize> {
        let conn = self.connect()?;
        let count = conn.execute(
            "UPDATE telemetry SET label = NULL WHERE source = 'device' AND label = ?1",
            params![label],
        )?;
        Ok(count)
    }
}

#[derive(Debug, Clone, Serialize)]
pub struct SessionProgress {
    pub rows: usize,
    pub duration_min: f64,
    pub counts: BTreeMap<String, usize>,
}

pub fn session_progress(labelled_device_rows: &[TelemetryRow], session_gap_s: f64) -> Option<SessionProgress> {
    if labelled_device_rows.is_empty() {
        return None;
    }
    let mut start = labelled_device_rows.len() - 1;
    while start > 0 {
        let gap = labelled_device_rows[start].ts - labelled_device_rows[start - 1].ts;
        if gap > session_gap_s {
            break;
        }
        start -= 1;
    }
    let slice = &labelled_device_rows[start..];
    let duration_min = ((slice.last()?.ts - slice.first()?.ts) / 60.0).max(0.0);
    let mut counts = BTreeMap::new();
    for row in slice {
        if let Some(label) = &row.label {
            *counts.entry(label.clone()).or_insert(0) += 1;
        }
    }
    Some(SessionProgress {
        rows: slice.len(),
        duration_min: round1(duration_min),
        counts,
    })
}

fn format_wib_iso(ts: f64) -> String {
    let secs = ts.trunc() as i64;
    let nanos = ((ts - ts.trunc()).max(0.0) * 1e9) as u32;
    let offset = chrono::FixedOffset::east_opt(7 * 3600).expect("valid UTC+7");
    chrono::DateTime::from_timestamp(secs, nanos)
        .map(|dt| dt.with_timezone(&offset).to_rfc3339())
        .unwrap_or_default()
}

pub fn dataset_to_csv(rows: &[TelemetryRow]) -> String {
    let mut out = String::from("timestamp,temperature,humidity,light,mq2,sg,sd,st,sh,sv,label,source\n");
    for r in rows {
        out.push_str(&format!(
            "{},{},{},{},{},{},{},{},{},{},{},{}\n",
            format_wib_iso(r.ts),
            fmt_opt_f64(r.temperature),
            fmt_opt_f64(r.humidity),
            fmt_opt_f64(r.light),
            fmt_opt_f64(r.mq2),
            fmt_opt_f64(r.sg),
            fmt_opt_f64(r.sd),
            fmt_opt_f64(r.st),
            fmt_opt_f64(r.sh),
            fmt_opt_f64(r.sv),
            fmt_opt_str(&r.label),
            csv_escape(&r.source),
        ));
    }
    out
}

fn map_row(r: &Row<'_>) -> rusqlite::Result<TelemetryRow> {
    let probs_raw: Option<String> = r.get(21)?;
    let probabilities = probs_raw
        .as_deref()
        .and_then(|s| serde_json::from_str::<BTreeMap<String, f64>>(s).ok());
    Ok(TelemetryRow {
        id: Some(r.get(0)?),
        ts: r.get(1)?,
        source: r.get(2)?,
        temperature: r.get(3)?,
        humidity: r.get(4)?,
        light: r.get(5)?,
        mq2: r.get(6)?,
        sg: r.get(7)?,
        sd: r.get(8)?,
        st: r.get(9)?,
        sh: r.get(10)?,
        sv: r.get(11)?,
        wrs: r.get(12)?,
        device_status: r.get(13)?,
        led: r.get(14)?,
        vent: r.get(15)?,
        servo_angle: r.get(16)?,
        fan: r.get(17)?,
        mode: r.get(18)?,
        prediction: r.get(19)?,
        confidence: r.get(20)?,
        probabilities,
        label: r.get(22)?,
        inference: r.get(23)?,
        engine: r.get(24)?,
        device_model: r.get(25)?,
    })
}

pub(crate) fn round1(v: f64) -> f64 {
    (v * 10.0).round() / 10.0
}

fn field_value(row: &TelemetryRow, name: &str) -> Option<f64> {
    match name {
        "temperature" => row.temperature,
        "humidity" => row.humidity,
        "mq2" => row.mq2,
        "light" => row.light,
        "sg" => row.sg,
        "sd" => row.sd,
        "sv" => row.sv,
        _ => None,
    }
}

pub fn summarize_history(rows: &[TelemetryRow]) -> HistorySummary {
    let mut fields = BTreeMap::new();
    for name in SUMMARY_FIELDS {
        let mut values = Accumulator::default();
        for row in rows {
            values.add(field_value(row, name));
        }
        if let Some(stats) = values.stats() {
            fields.insert(name.to_string(), stats);
        }
    }

    let mut predictions = BTreeMap::new();
    for row in rows {
        if let Some(label) = &row.prediction {
            *predictions.entry(label.clone()).or_insert(0) += 1;
        }
    }

    HistorySummary {
        readings: rows.len(),
        fields,
        predictions,
    }
}

fn csv_escape(value: &str) -> String {
    if value.contains(',') || value.contains('"') || value.contains('\n') || value.contains('\r') {
        format!("\"{}\"", value.replace('"', "\"\""))
    } else {
        value.to_string()
    }
}

fn fmt_opt_f64(v: Option<f64>) -> String {
    v.map(|x| format!("{x}")).unwrap_or_default()
}

fn fmt_opt_i64(v: Option<i64>) -> String {
    v.map(|x| x.to_string()).unwrap_or_default()
}

fn fmt_opt_str(v: &Option<String>) -> String {
    v.as_deref().map(csv_escape).unwrap_or_default()
}

pub fn history_to_csv(rows: &[TelemetryRow]) -> String {
    let mut out = String::from(
        "timestamp,ts,source,temperature,humidity,light,mq2,sg,sd,st,sh,sv,wrs,device_status,led,vent,servo_angle,fan,mode,prediction,confidence,label,inference,engine,device_model\n",
    );
    for r in rows {
        let secs = r.ts.trunc() as i64;
        let nanos = ((r.ts - r.ts.trunc()).max(0.0) * 1e9) as u32;
        let iso = chrono::DateTime::from_timestamp(secs, nanos)
            .map(|dt| dt.to_rfc3339())
            .unwrap_or_default();
        out.push_str(&format!(
            "{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{}\n",
            iso,
            r.ts,
            csv_escape(&r.source),
            fmt_opt_f64(r.temperature),
            fmt_opt_f64(r.humidity),
            fmt_opt_f64(r.light),
            fmt_opt_f64(r.mq2),
            fmt_opt_f64(r.sg),
            fmt_opt_f64(r.sd),
            fmt_opt_f64(r.st),
            fmt_opt_f64(r.sh),
            fmt_opt_f64(r.sv),
            fmt_opt_f64(r.wrs),
            fmt_opt_str(&r.device_status),
            fmt_opt_str(&r.led),
            fmt_opt_str(&r.vent),
            fmt_opt_i64(r.servo_angle),
            fmt_opt_i64(r.fan),
            fmt_opt_str(&r.mode),
            fmt_opt_str(&r.prediction),
            fmt_opt_f64(r.confidence),
            fmt_opt_str(&r.label),
            fmt_opt_str(&r.inference),
            fmt_opt_str(&r.engine),
            fmt_opt_str(&r.device_model),
        ));
    }
    out
}

#[cfg(test)]
mod tests {
    use super::*;
    use tempfile::NamedTempFile;

    #[test]
    fn round_trips_telemetry_and_summary() {
        let tmp = NamedTempFile::new().expect("temp file");
        let db = Db::open(tmp.path()).expect("open db");

        let mut probs = BTreeMap::new();
        probs.insert("AMAN".to_string(), 0.88);
        probs.insert("BERESIKO".to_string(), 0.10);
        probs.insert("BAHAYA".to_string(), 0.02);

        let row = TelemetryRow {
            ts: 1_700_000_000.0,
            source: "sim".to_string(),
            temperature: Some(29.4),
            humidity: Some(61.0),
            sg: Some(12.3),
            prediction: Some("AMAN".to_string()),
            confidence: Some(0.88),
            probabilities: Some(probs),
            inference: Some("dashboard".to_string()),
            ..Default::default()
        };
        let id = db.insert(&row).expect("insert");
        assert!(id > 0);

        let latest = db.latest(Some("sim")).expect("latest").expect("some row");
        assert_eq!(latest.temperature, Some(29.4));
        assert_eq!(latest.prediction.as_deref(), Some("AMAN"));
        assert!(latest.probabilities.as_ref().unwrap().contains_key("AMAN"));

        let hist = db.history(1_699_999_999.0, Some("sim"), None).expect("history");
        assert_eq!(hist.len(), 1);
        let summary = summarize_history(&hist);
        assert_eq!(summary.readings, 1);
        assert_eq!(summary.predictions.get("AMAN"), Some(&1));

        let csv = history_to_csv(&hist);
        assert!(csv.contains("temperature,humidity"));
        assert!(csv.contains("29.4,61"));

        // Verify dataset invariant: only device rows appear in dataset_rows / label_counts / clear_label
        let dev_row = TelemetryRow {
            ts: 1_700_000_010.0,
            source: "device".to_string(),
            temperature: Some(30.0),
            humidity: Some(55.0),
            label: Some("BERESIKO".to_string()),
            ..Default::default()
        };
        let dev_row_2 = TelemetryRow {
            ts: 1_700_000_025.0,
            source: "device".to_string(),
            temperature: Some(30.5),
            humidity: Some(54.0),
            label: Some("BAHAYA".to_string()),
            ..Default::default()
        };
        db.insert(&dev_row).unwrap();
        db.insert(&dev_row_2).unwrap();
        assert_eq!(db.label_counts().unwrap().get("BERESIKO"), Some(&1));
        assert_eq!(db.label_counts().unwrap().get("BAHAYA"), Some(&1));
        let ds = db.dataset_rows().unwrap();
        assert_eq!(ds.len(), 2);
        let prog = session_progress(&ds, 30.0).expect("session");
        assert_eq!(prog.rows, 2);
        let ds_csv = dataset_to_csv(&ds);
        assert!(ds_csv.starts_with("timestamp,temperature,humidity,light,mq2,sg,sd,st,sh,sv,label,source\n"));
        assert!(ds_csv.contains("BERESIKO,device"));
        assert_eq!(db.clear_label("BERESIKO").unwrap(), 1);
        assert_eq!(db.dataset_rows().unwrap().len(), 1);
    }
}
