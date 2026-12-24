//! Condenses a telemetry window into evenly spaced slots and sustained episodes. A week of
//! readings becomes tens of kilobytes instead of more than a hundred megabytes.

use std::collections::BTreeMap;

use serde::Serialize;

use crate::config::SESSION_GAP_S;
use crate::db::{round1, Accumulator, HistorySummary};
use crate::telemetry::LABELS;

/// The classifier flickers around its decision boundary, so a raised condition only counts as an
/// episode once it has held this long.
const MIN_EPISODE_S: f64 = 30.0;
/// Episodes closer together than this are reported as one.
const MERGE_EPISODES_S: f64 = 60.0;
/// BAHAYA readings needed before a slot or an episode is reported as BAHAYA.
const MIN_DANGER_READINGS: usize = 3;

const FIELDS: [&str; 4] = ["temperature", "humidity", "mq2", "sg"];
const SG: usize = 3;

pub struct Reading {
    pub ts: f64,
    /// Index into `LABELS`, or `None` when the reading was not classified.
    pub level: Option<usize>,
    /// Same order as `FIELDS`.
    pub values: [Option<f64>; 4],
}

/// Condition of one reading as an index into `LABELS`. Keep in step with `readingCondition` in the web app.
///
/// The alarm always counts: when a sensor fails, the firmware sounds it and reports BAHAYA while its last
/// prediction stays the same. Without a prediction, the firmware's own status is all there is.
pub fn reading_level(prediction: Option<&str>, device_status: Option<&str>) -> Option<usize> {
    let level = |label: Option<&str>| LABELS.iter().position(|known| Some(*known) == label);
    match level(device_status) {
        Some(2) => Some(2),
        status => level(prediction).or(status),
    }
}

#[derive(Debug, Clone, Serialize)]
pub struct Slot {
    pub ts: f64,
    pub readings: usize,
    pub temperature: Option<f64>,
    pub humidity: Option<f64>,
    pub mq2: Option<f64>,
    pub sg: Option<f64>,
    /// Condition without classifier flicker, consistent with the episodes.
    pub condition: Option<&'static str>,
}

#[derive(Debug, Clone, Serialize, PartialEq)]
pub struct Episode {
    pub start: f64,
    pub end: f64,
    pub condition: &'static str,
    pub peak_sg: f64,
    pub ongoing: bool,
}

#[derive(Debug, Clone, Serialize)]
pub struct HistoryOverview {
    pub from: f64,
    pub to: f64,
    pub slot_s: f64,
    /// Time covered by classified readings; pauses in the data do not count.
    pub monitored_s: f64,
    pub summary: HistorySummary,
    /// Only slots that contain readings, oldest first.
    pub slots: Vec<Slot>,
    pub episodes: Vec<Episode>,
}

#[derive(Default)]
struct SlotTotals {
    readings: usize,
    levels: [usize; 3],
    values: [Accumulator; 4],
}

/// Consecutive readings above AMAN.
struct Streak {
    start: f64,
    end: f64,
    danger: usize,
    peak_sg: f64,
}

pub struct OverviewBuilder {
    from: f64,
    to: f64,
    slot_s: f64,
    readings: usize,
    monitored_s: f64,
    levels: [usize; 3],
    values: [Accumulator; 4],
    slots: BTreeMap<i64, SlotTotals>,
    last_classified: Option<f64>,
    streak: Option<Streak>,
    episodes: Vec<Streak>,
}

impl OverviewBuilder {
    pub fn new(from: f64, to: f64, slot_s: f64) -> Self {
        Self {
            from,
            to,
            slot_s,
            readings: 0,
            monitored_s: 0.0,
            levels: [0; 3],
            values: Default::default(),
            slots: BTreeMap::new(),
            last_classified: None,
            streak: None,
            episodes: Vec::new(),
        }
    }

    /// Readings must arrive in time order.
    pub fn push(&mut self, reading: Reading) {
        let index = ((reading.ts - self.from) / self.slot_s).floor() as i64;
        let slot = self.slots.entry(index).or_default();
        self.readings += 1;
        slot.readings += 1;
        for (i, value) in reading.values.into_iter().enumerate() {
            slot.values[i].add(value);
            self.values[i].add(value);
        }

        let Some(level) = reading.level else { return };
        slot.levels[level] += 1;
        self.levels[level] += 1;

        if let Some(previous) = self.last_classified.replace(reading.ts) {
            let gap = reading.ts - previous;
            if gap <= SESSION_GAP_S {
                self.monitored_s += gap;
            } else {
                self.end_streak();
            }
        }
        if level == 0 {
            self.end_streak();
            return;
        }
        let streak = self.streak.get_or_insert(Streak {
            start: reading.ts,
            end: reading.ts,
            danger: 0,
            peak_sg: 0.0,
        });
        streak.end = reading.ts;
        streak.danger += usize::from(level == 2);
        streak.peak_sg = streak.peak_sg.max(reading.values[SG].unwrap_or(0.0));
    }

    fn end_streak(&mut self) {
        let Some(streak) = self.streak.take() else { return };
        if streak.end - streak.start < MIN_EPISODE_S {
            return;
        }
        match self.episodes.last_mut() {
            Some(last) if streak.start - last.end < MERGE_EPISODES_S => {
                last.end = streak.end;
                last.danger += streak.danger;
                last.peak_sg = last.peak_sg.max(streak.peak_sg);
            }
            _ => self.episodes.push(streak),
        }
    }

    pub fn finish(mut self) -> HistoryOverview {
        self.end_streak();

        let slots = self
            .slots
            .iter()
            .map(|(index, totals)| {
                let start = self.from + *index as f64 * self.slot_s;
                let mean = |i: usize| totals.values[i].stats().map(|s| s.mean);
                Slot {
                    ts: start,
                    readings: totals.readings,
                    temperature: mean(0),
                    humidity: mean(1),
                    mq2: mean(2),
                    sg: mean(SG),
                    condition: self.slot_condition(start, &totals.levels),
                }
            })
            .collect();

        HistoryOverview {
            from: self.from,
            to: self.to,
            slot_s: self.slot_s,
            monitored_s: self.monitored_s.round(),
            summary: HistorySummary {
                readings: self.readings,
                fields: FIELDS
                    .iter()
                    .zip(&self.values)
                    .filter_map(|(name, acc)| Some((name.to_string(), acc.stats()?)))
                    .collect(),
                predictions: LABELS
                    .iter()
                    .zip(self.levels)
                    .filter(|(_, n)| *n > 0)
                    .map(|(label, n)| (label.to_string(), n))
                    .collect(),
            },
            slots,
            episodes: self
                .episodes
                .iter()
                .map(|e| Episode {
                    start: e.start,
                    end: e.end,
                    condition: raised_condition(e.danger, usize::MAX),
                    peak_sg: round1(e.peak_sg),
                    ongoing: self.to - e.end <= SESSION_GAP_S,
                })
                .collect(),
        }
    }

    fn slot_condition(&self, start: f64, levels: &[usize; 3]) -> Option<&'static str> {
        let classified: usize = levels.iter().sum();
        if classified == 0 {
            return None;
        }
        let end = start + self.slot_s;
        if self.episodes.iter().any(|e| e.start < end && e.end >= start) {
            Some(raised_condition(levels[2], classified))
        } else {
            Some(LABELS[0])
        }
    }
}

fn raised_condition(danger: usize, classified: usize) -> &'static str {
    if danger >= MIN_DANGER_READINGS.min(classified) {
        LABELS[2]
    } else {
        LABELS[1]
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    /// One reading every 2.5 s, like the simulator. Levels: 0 AMAN, 1 BERESIKO, 2 BAHAYA.
    fn build(levels: &[usize], slot_s: f64) -> HistoryOverview {
        let from = 1_000.0;
        let to = from + levels.len() as f64 * 2.5;
        let mut builder = OverviewBuilder::new(from, to, slot_s);
        for (i, level) in levels.iter().enumerate() {
            builder.push(Reading {
                ts: from + i as f64 * 2.5,
                level: Some(*level),
                values: [Some(29.0), Some(60.0), None, Some(*level as f64 * 30.0)],
            });
        }
        builder.finish()
    }

    #[test]
    fn the_alarm_outranks_the_prediction() {
        assert_eq!(reading_level(Some("AMAN"), Some("BAHAYA")), Some(2));
        assert_eq!(reading_level(Some("BAHAYA"), Some("BERESIKO")), Some(2));
        assert_eq!(reading_level(Some("AMAN"), Some("BERESIKO")), Some(0));
        assert_eq!(reading_level(None, Some("BERESIKO")), Some(1));
        assert_eq!(reading_level(Some("AMAN"), None), Some(0));
        assert_eq!(reading_level(None, Some("booting")), None);
    }

    #[test]
    fn ignores_classifier_flicker() {
        let flicker: Vec<usize> = (0..240).map(|i| usize::from(i % 4 == 0)).collect();
        let overview = build(&flicker, 60.0);
        assert!(overview.episodes.is_empty());
        assert!(overview.slots.iter().all(|s| s.condition == Some("AMAN")));
        // The raw label counts stay available for diagnostics.
        assert_eq!(overview.summary.predictions["BERESIKO"], 60);
    }

    #[test]
    fn reports_and_merges_sustained_episodes() {
        // 60 s raised, 25 s calm, 60 s raised, then calm: one episode.
        let mut levels = vec![0; 24];
        levels.extend(vec![1; 25]);
        levels.extend(vec![0; 9]);
        levels.extend(vec![2; 25]);
        levels.extend(vec![0; 60]);
        let overview = build(&levels, 60.0);
        assert_eq!(overview.episodes.len(), 1);
        let episode = &overview.episodes[0];
        assert_eq!(episode.start, 1_000.0 + 24.0 * 2.5);
        assert_eq!(episode.end, 1_000.0 + 82.0 * 2.5);
        assert_eq!(episode.condition, "BAHAYA");
        assert_eq!(episode.peak_sg, 60.0);
        assert!(!episode.ongoing);
        assert_eq!(overview.slots.first().unwrap().condition, Some("AMAN"));
        assert!(overview.slots.iter().any(|s| s.condition == Some("BAHAYA")));
        assert_eq!(overview.slots.last().unwrap().condition, Some("AMAN"));
    }

    #[test]
    fn one_stray_danger_reading_does_not_raise_an_episode_to_bahaya() {
        let mut levels = vec![1; 40];
        levels[20] = 2;
        let overview = build(&levels, 60.0);
        assert_eq!(overview.episodes[0].condition, "BERESIKO");
        assert!(overview.episodes[0].ongoing);
        assert_eq!(overview.slots[0].condition, Some("BERESIKO"));
    }

    #[test]
    fn pauses_end_episodes_and_do_not_count_as_monitored() {
        let mut builder = OverviewBuilder::new(0.0, 4_000.0, 300.0);
        let mut push = |ts: f64, level: Option<usize>| {
            builder.push(Reading { ts, level, values: [Some(30.0), None, None, Some(40.0)] });
        };
        for i in 0..20 {
            push(i as f64 * 2.5, Some(1));
        }
        for i in 0..20 {
            push(3_600.0 + i as f64 * 2.5, Some(1));
        }
        push(3_650.0, None);
        let overview = builder.finish();
        assert_eq!(overview.episodes.len(), 2);
        assert_eq!(overview.monitored_s, 95.0);
        assert_eq!(overview.slots.len(), 2);
        assert_eq!(overview.summary.readings, 41);
        assert_eq!(overview.summary.predictions.values().sum::<usize>(), 40);
    }

    #[test]
    fn empty_window_is_empty() {
        let overview = OverviewBuilder::new(0.0, 100.0, 10.0).finish();
        assert!(overview.slots.is_empty() && overview.episodes.is_empty());
        assert_eq!(overview.monitored_s, 0.0);
        assert!(overview.summary.fields.is_empty());
    }
}
