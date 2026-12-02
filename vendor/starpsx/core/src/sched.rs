use arrayvec::ArrayVec;

use crate::cdrom::ResponseType;
use crate::consts::HBLANK_DURATION;
use crate::consts::LINE_DURATION;

#[derive(Clone, Copy, PartialEq, Eq)]
pub struct TimerInterrupt {
    pub which: usize,
    pub toggle: bool,
}

#[derive(PartialEq, Clone, Eq)]
pub enum Event {
    VBlankStart,
    VBlankEnd,
    HBlankStart,
    HBlankEnd,
    Timer(TimerInterrupt),
    CdromResultIrq(ResponseType),
    SerialSend,
    DsrOff,
    SpuTick,
}

pub struct Task {
    pub event: Event,
    pub cycle: u64,
    pub repeat: Option<u64>,
}

#[derive(Default)]
pub struct EventScheduler {
    sysclk: u64,
    tasks: ArrayVec<Task, 32>,
}

impl EventScheduler {
    pub const fn sysclk(&self) -> u64 {
        self.sysclk
    }

    pub const fn advance(&mut self, used_cycles: u64) {
        self.sysclk = self.sysclk.saturating_add(used_cycles);
    }

    /// Number of system cycles remaining until the next scheduled event.
    ///
    /// A zero result means at least one event is ready to be processed.
    pub fn cycles_until_next_event(&self) -> Option<u64> {
        self.tasks
            .first()
            .map(|task| task.cycle.saturating_sub(self.sysclk))
    }

    /// Remove and return the next event once its scheduled cycle has arrived.
    ///
    /// Repeating events are anchored to their previous deadline, not to the
    /// current system clock. This prevents timing drift when the CPU reaches
    /// an event a little late.
    pub fn get_next_event(&mut self) -> Option<Event> {
        if self.sysclk < self.tasks.first()?.cycle {
            return None;
        }

        let task = self.tasks.remove(0);

        if let Some(period) = task.repeat.filter(|period| *period != 0)
            && let Some(next_cycle) = task.cycle.checked_add(period)
        {
            self.insert_task(task.event.clone(), next_cycle, Some(period));
        }

        Some(task.event)
    }

    pub fn unschedule(&mut self, event: &Event) {
        self.tasks.retain(|e| e.event != *event);
    }

    pub fn schedule(&mut self, event: Event, cycles_length: u64, repeat: Option<u64>) {
        self.unschedule(&event);

        let cycle = self.sysclk.saturating_add(cycles_length);
        self.insert_task(event, cycle, repeat);
    }

    fn insert_task(&mut self, event: Event, cycle: u64, repeat: Option<u64>) {
        // Insert after events at the same cycle so their scheduling order is stable.
        let pos = self
            .tasks
            .iter()
            .position(|task| task.cycle > cycle)
            .unwrap_or(self.tasks.len());

        self.tasks.insert(pos, Task { event, cycle, repeat });
    }

    pub fn init_with_events(&mut self) {
        self.schedule(
            Event::VBlankStart,
            LINE_DURATION * 240,
            Some(LINE_DURATION * 263),
        );

        self.schedule(
            Event::VBlankEnd,
            LINE_DURATION * 263,
            Some(LINE_DURATION * 263),
        );

        self.schedule(
            Event::HBlankStart,
            LINE_DURATION - HBLANK_DURATION,
            Some(LINE_DURATION),
        );

        self.schedule(Event::HBlankEnd, LINE_DURATION, Some(LINE_DURATION));

        // SPU clocks at 44100Hz, which translates to 768 cycles
        self.schedule(Event::SpuTick, 768, Some(768));
    }
}


#[cfg(test)]
mod tests {
    use super::{Event, EventScheduler};

    #[test]
    fn repeating_events_keep_their_original_deadlines_after_overshoot() {
        let mut scheduler = EventScheduler::default();
        scheduler.schedule(Event::SpuTick, 10, Some(10));
        scheduler.advance(35);

        for _ in 0..3 {
            assert_eq!(scheduler.get_next_event(), Some(Event::SpuTick));
        }

        assert_eq!(scheduler.cycles_until_next_event(), Some(5));
        assert_eq!(scheduler.get_next_event(), None);
    }

    #[test]
    fn events_with_equal_deadlines_keep_insertion_order() {
        let mut scheduler = EventScheduler::default();
        scheduler.schedule(Event::HBlankStart, 8, None);
        scheduler.schedule(Event::VBlankStart, 8, None);
        scheduler.advance(8);

        assert_eq!(scheduler.get_next_event(), Some(Event::HBlankStart));
        assert_eq!(scheduler.get_next_event(), Some(Event::VBlankStart));
        assert_eq!(scheduler.get_next_event(), None);
    }

    #[test]
    fn zero_period_repeat_does_not_reschedule_forever() {
        let mut scheduler = EventScheduler::default();
        scheduler.schedule(Event::SpuTick, 0, Some(0));

        assert_eq!(scheduler.get_next_event(), Some(Event::SpuTick));
        assert_eq!(scheduler.get_next_event(), None);
    }
}
