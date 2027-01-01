//! The flight recorder: what the PC did over time, in a ring that never grows beyond its limit.
use serde::Serialize;
use std::collections::VecDeque;

#[derive(Clone, Copy, Debug, Default, Serialize, PartialEq)]
pub struct Sample {
    /// Seconds since the recording began.
    pub at: f32,
    pub cpu: f32,
    pub mem: f32,
    pub gpu: Option<f32>,
    pub disk: Option<f32>,
    /// Bytes per second.
    pub down: f64,
    pub up: f64,
    pub gpu_temp: Option<f32>,
    pub gpu_watt: Option<f32>,
}
#[derive(Clone, Debug, Serialize, PartialEq)]
pub struct Event {
    pub at: f32,
    pub clock: String,
    pub what: String,
    pub source: String,
}
#[derive(Default)]
pub struct Recorder {
    pub samples: VecDeque<Sample>,
    pub events: VecDeque<Event>,
    pub limit: usize,
    pub running: bool,
    pub paused: bool,
    high: bool,
}

impl Recorder {
    pub fn start(&mut self, limit: usize, clock: String) {
        *self = Recorder {
            limit: limit.max(60),
            running: true,
            ..Default::default()
        };
        self.note(0.0, clock, "Recording started", "System");
    }
    pub fn note(&mut self, at: f32, clock: String, what: &str, source: &str) {
        if self.events.len() >= 500 {
            self.events.pop_front();
        }
        self.events.push_back(Event {
            at,
            clock,
            what: what.into(),
            source: source.into(),
        });
    }
    /// `busiest`: the program that uses the processor most now.
    pub fn push(&mut self, s: Sample, clock: String, busiest: &str) {
        if !self.running || self.paused {
            return;
        }
        // A spike begins well above what was usual in the last minute, and is told once.
        let n = self.samples.len().min(60);
        let usual = self
            .samples
            .iter()
            .rev()
            .take(60)
            .map(|x| x.cpu)
            .sum::<f32>()
            / n.max(1) as f32;
        let high = n >= 5 && s.cpu > 60.0 && s.cpu > usual + 30.0;
        if high && !self.high {
            self.note(s.at, clock, "CPU spike", busiest);
        }
        self.high = high || (self.high && s.cpu > usual + 15.0);
        if self.samples.len() >= self.limit {
            self.samples.pop_front();
        }
        self.samples.push_back(s);
    }
    pub fn csv(&self) -> String {
        let o = |v: Option<f32>| v.map_or(String::new(), |v| format!("{v:.1}"));
        let mut s = String::from(
            "seconds,cpu_percent,memory_percent,gpu_percent,disk_percent,download_bytes_s,upload_bytes_s,gpu_temp_c,gpu_power_w\r\n",
        );
        for x in &self.samples {
            s += &format!(
                "{:.1},{:.1},{:.1},{},{},{:.0},{:.0},{},{}\r\n",
                x.at,
                x.cpu,
                x.mem,
                o(x.gpu),
                o(x.disk),
                x.down,
                x.up,
                o(x.gpu_temp),
                o(x.gpu_watt)
            );
        }
        s
    }
    pub fn json(&self) -> String {
        serde_json::json!({ "samples": self.samples, "events": self.events }).to_string()
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn bounded_and_tells_a_spike_once() {
        let mut r = Recorder::default();
        r.push(Sample::default(), String::new(), "");
        assert!(r.samples.is_empty());
        r.start(100, "10:00:00".into());
        for i in 0..300 {
            let cpu = if (200..203).contains(&i) { 95.0 } else { 8.0 };
            r.push(
                Sample {
                    at: i as f32,
                    cpu,
                    ..Default::default()
                },
                "10:03:20".into(),
                "Code",
            );
        }
        assert_eq!(r.samples.len(), 100);
        assert_eq!(
            r.events
                .iter()
                .filter(|e| e.what == "CPU spike" && e.source == "Code")
                .count(),
            1
        );
        assert_eq!(r.csv().lines().count(), 101);
        assert!(serde_json::from_str::<serde_json::Value>(&r.json()).is_ok());
    }
}
