//! In-memory guards for the public API. One process serves the whole site, so no shared store is needed.

use std::collections::{HashMap, VecDeque};
use std::sync::{Mutex, MutexGuard, PoisonError};
use std::time::{Duration, Instant};

fn lock<T>(mutex: &Mutex<T>) -> MutexGuard<'_, T> {
    mutex.lock().unwrap_or_else(PoisonError::into_inner)
}

/// Sliding-window limit per key.
pub struct RateLimiter {
    max: usize,
    window: Duration,
    hits: Mutex<HashMap<String, VecDeque<Instant>>>,
}

impl RateLimiter {
    pub fn new(max: usize, window: Duration) -> Self {
        Self {
            max,
            window,
            hits: Mutex::new(HashMap::new()),
        }
    }

    /// How long `key` has to wait, or `None` while it is under the limit.
    pub fn retry_after(&self, key: &str) -> Option<Duration> {
        self.retry_after_at(key, Instant::now())
    }

    pub fn record(&self, key: &str) {
        self.record_at(key, Instant::now());
    }

    fn retry_after_at(&self, key: &str, now: Instant) -> Option<Duration> {
        if self.max == 0 {
            return Some(self.window);
        }
        let hits = lock(&self.hits);
        let ages: Vec<Duration> = hits
            .get(key)?
            .iter()
            .map(|t| now.duration_since(*t))
            .filter(|age| *age < self.window)
            .collect();
        // The next slot frees up when the oldest hit that still counts expires.
        let oldest = ages.len().checked_sub(self.max)?;
        Some(self.window - ages[oldest])
    }

    fn record_at(&self, key: &str, now: Instant) {
        let mut hits = lock(&self.hits);
        // Forget expired keys so the map cannot grow without bound.
        hits.retain(|_, times| {
            times.retain(|t| now.duration_since(*t) < self.window);
            !times.is_empty()
        });
        hits.entry(key.to_string()).or_default().push_back(now);
    }
}

/// One-time tokens for downloads. Plain links, and the system browser the Tauri app opens them in,
/// cannot send the control password as a header.
pub struct DownloadTokens {
    ttl: Duration,
    issued: Mutex<HashMap<String, Instant>>,
}

impl DownloadTokens {
    pub fn new(ttl: Duration) -> Self {
        Self {
            ttl,
            issued: Mutex::new(HashMap::new()),
        }
    }

    pub fn issue(&self) -> String {
        let token = format!("{:032x}", rand::random::<u128>());
        let mut issued = lock(&self.issued);
        issued.retain(|_, at| at.elapsed() < self.ttl);
        issued.insert(token.clone(), Instant::now());
        token
    }

    /// Accepts each token once, and only while it is fresh.
    pub fn redeem(&self, token: &str) -> bool {
        lock(&self.issued)
            .remove(token)
            .is_some_and(|at| at.elapsed() < self.ttl)
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    const MINUTE: Duration = Duration::from_secs(60);

    #[test]
    fn limits_each_key_within_a_sliding_window() {
        let limiter = RateLimiter::new(2, MINUTE);
        let start = Instant::now();
        assert_eq!(limiter.retry_after_at("a", start), None);
        limiter.record_at("a", start);
        limiter.record_at("a", start + Duration::from_secs(20));

        let now = start + Duration::from_secs(30);
        assert_eq!(limiter.retry_after_at("a", now), Some(Duration::from_secs(30)));
        assert_eq!(limiter.retry_after_at("b", now), None);

        // The first hit has expired, so one slot is free again.
        assert_eq!(limiter.retry_after_at("a", start + Duration::from_secs(61)), None);
    }

    #[test]
    fn forgets_expired_keys_and_can_be_switched_off() {
        let limiter = RateLimiter::new(1, MINUTE);
        let start = Instant::now();
        limiter.record_at("old", start);
        limiter.record_at("new", start + 2 * MINUTE);
        assert_eq!(lock(&limiter.hits).len(), 1);

        assert!(RateLimiter::new(0, MINUTE).retry_after("anyone").is_some());
    }

    #[test]
    fn download_tokens_work_once_and_expire() {
        let tokens = DownloadTokens::new(MINUTE);
        let token = tokens.issue();
        assert_eq!(token.len(), 32);
        assert!(!tokens.redeem("something-else"));
        assert!(tokens.redeem(&token));
        assert!(!tokens.redeem(&token));

        let expired = DownloadTokens::new(Duration::ZERO);
        let token = expired.issue();
        assert!(!expired.redeem(&token));
    }
}
