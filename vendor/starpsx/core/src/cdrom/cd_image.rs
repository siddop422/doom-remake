use tracing::debug;

use crate::consts::SECTOR_SIZE;

pub struct Image {
    read_head: usize,
    data: Box<[u8]>,
    tracks: Box<[cue::Track]>,
}

impl Image {
    pub fn from_bytes(bytes: Vec<u8>) -> Self {
        // Add 2 seconds of zero padding to disk image (missing in rips)
        let mut data = vec![0u8; 2 * 75 * SECTOR_SIZE];
        data.extend(bytes);

        Self {
            read_head: SECTOR_SIZE * 75 * 2, // 2 seconds,
            data: data.into_boxed_slice(),
            tracks: Box::new([cue::Track::single()]),
        }
    }

    pub fn from_disc(disc: cue::Disc) -> Self {
        Self {
            read_head: SECTOR_SIZE * 75 * 2, // 2 seconds,
            data: disc.sectors,
            tracks: disc.tracks,
        }
    }

    pub fn first_track_id(&self) -> u8 {
        self.tracks.first().expect("first track id").id
    }

    pub fn last_track_id(&self) -> u8 {
        self.tracks.last().expect("last track id").id
    }

    pub fn track_mm_ss_ff(&self, track_id: u8) -> (u8, u8, u8) {
        let track = &self.tracks[track_id as usize - 1];

        let start = if track.indexes[0].id == 1 {
            track.indexes[0].lba
        } else {
            track.indexes[1].lba
        };

        mm_ss_ff(start)
    }

    pub fn last_track_end(&self) -> (u8, u8, u8) {
        mm_ss_ff(self.data.len()) // total length of the disk
    }

    pub const fn reset_read_head(&mut self) {
        self.read_head = SECTOR_SIZE * 75 * 2; // 2 seconds
    }

    pub fn current_position_info(&self) -> [u8; 8] {
        let current_track = self
            .tracks
            .partition_point(|t| t.indexes[0].lba <= self.read_head)
            .saturating_sub(1);

        let current_track = &self.tracks[current_track];

        let current_index = current_track
            .indexes
            .partition_point(|i| i.lba <= self.read_head)
            .saturating_sub(1);

        let current_index = &current_track.indexes[current_index];

        let track_pos = mm_ss_ff(self.read_head.saturating_sub(current_index.lba));
        let disk_pos = mm_ss_ff(self.read_head);

        [
            current_track.id,
            current_index.id,
            track_pos.0,
            track_pos.1,
            track_pos.2,
            disk_pos.0,
            disk_pos.1,
            disk_pos.2,
        ]
    }

    pub fn current_header_info(&self) -> [u8; 8] {
        let Some(end) = self.read_head.checked_add(SECTOR_SIZE) else {
            return [0; 8];
        };
        let Some(current_sector) = self.data.get(self.read_head..end) else {
            return [0; 8];
        };

        // Copy of header and subheader. A seek beyond the image is reported
        // as an empty header rather than indexing outside the disc buffer.
        current_sector[0xC..0xC + 8].try_into().unwrap_or([0; 8])
    }

    pub const fn seek_location(&mut self, mins: u8, secs: u8, sect: u8) {
        let total_sectors = ((mins as usize) * 60 * 75) + ((secs as usize) * 75) + (sect as usize);
        self.read_head = total_sectors * SECTOR_SIZE;
    }

    pub fn advance_sector(&mut self) -> Option<Vec<u8>> {
        debug!(
            target: "cdrom",
            LBA = self.read_head / SECTOR_SIZE,
            read_head = %mm_ss_ff_str(self.read_head),
            "reading sector"
        );

        let end = self.read_head.checked_add(SECTOR_SIZE)?;
        let sector = self.data.get(self.read_head..end)?.to_vec();
        self.read_head = end;
        Some(sector)
    }
}

const fn mm_ss_ff(read_head: usize) -> (u8, u8, u8) {
    let sectors = read_head / SECTOR_SIZE;
    let secs = sectors / 75;
    let sect = sectors % 75;
    let mins = secs / 60;
    let secs = secs % 60;

    (mins as u8, secs as u8, sect as u8)
}

fn mm_ss_ff_str(read_head: usize) -> String {
    let i = mm_ss_ff(read_head);
    format!("{:02}:{:02}:{:02}", i.0, i.1, i.2)
}


#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn sector_read_returns_none_after_image_end() {
        let payload = vec![0xA5; SECTOR_SIZE];
        let mut image = Image::from_bytes(payload.clone());

        let sector = image.advance_sector().expect("first sector should exist");
        assert_eq!(sector, payload);
        assert!(image.advance_sector().is_none());
    }

    #[test]
    fn seek_past_image_does_not_panic() {
        let mut image = Image::from_bytes(vec![0x5A; SECTOR_SIZE]);
        image.seek_location(1, 0, 0);

        assert!(image.advance_sector().is_none());
        assert_eq!(image.current_header_info(), [0; 8]);
    }
}
