pub mod utils;
pub mod vec2;

use crate::utils::Color;
use crate::utils::DrawContext;
use crate::utils::RectTextureOptions;
use crate::utils::TextureOptions;
use crate::vec2::Vec2;
use crate::vec2::edge_function;
use crate::vec2::is_top_left;
use crate::vec2::needs_vertex_reordering;

const VRAM_WIDTH: usize = 1024;
const VRAM_HEIGHT: usize = 512;
const VRAM_SIZE: usize = VRAM_WIDTH * VRAM_HEIGHT;

pub struct Renderer {
    pub ctx: DrawContext,

    vram: Box<[u16; VRAM_SIZE]>,
    frame: FrameBuffer,
    frame_pool: Vec<FrameBuffer>,
}

#[derive(Clone)]
pub struct FrameBuffer {
    pub rgba: Vec<Color>,

    /// Resolution in pixels
    pub resolution: [usize; 2],
    pub is_interlaced: bool,
}

impl FrameBuffer {
    /// Create a width x height framebuffer fully black
    fn new(width: usize, height: usize, is_interlaced: bool) -> Self {
        Self {
            rgba: vec![Color::BLACK; width * height],
            is_interlaced,

            // Interlaced frames have duplicated rows
            resolution: [width, height],
        }
    }

    /// A fully black 1x1 framebuffer
    fn black() -> Self {
        Self {
            rgba: vec![Color::BLACK],
            resolution: [1, 1],
            is_interlaced: false,
        }
    }
}

impl Default for Renderer {
    fn default() -> Self {
        Self {
            ctx: DrawContext::default(),
            vram: vec![0; VRAM_SIZE].try_into().expect("vram alloc"),
            frame: FrameBuffer::black(),
            frame_pool: Vec::with_capacity(3),
        }
    }
}

impl Renderer {
    fn take_frame_buffer(&mut self, width: usize, height: usize, interlaced: bool) -> FrameBuffer {
        if let Some(index) = self.frame_pool.iter().position(|frame| {
            frame.resolution == [width, height] && frame.is_interlaced == interlaced
        }) {
            self.frame_pool.swap_remove(index)
        } else {
            FrameBuffer::new(width, height, interlaced)
        }
    }

    /// Return a completed frame from the frontend for reuse.
    pub fn recycle_frame_buffer(&mut self, frame: FrameBuffer) {
        let matching = self.frame_pool.iter().filter(|existing| {
            existing.resolution == frame.resolution && existing.is_interlaced == frame.is_interlaced
        }).count();
        if matching >= 2 {
            return;
        }
        // Keep a few buffers for each active display size without letting
        // old games/resolutions grow memory use indefinitely.
        if self.frame_pool.len() >= 8 {
            self.frame_pool.remove(0);
        }
        self.frame_pool.push(frame);
    }

    pub fn change_resolution(&mut self, width: u16, height: u16) {
        // Dont do anything if frame buffer size didnt change
        if width == self.ctx.display_width && height == self.ctx.display_height {
            return;
        }

        self.ctx.display_width = width;
        self.ctx.display_height = height;

        let width = width as usize;
        let height = height as usize * if self.ctx.interlaced { 1 } else { 2 };

        // Replace the frame buffer because resolution changed
        self.frame = self.take_frame_buffer(width, height, self.ctx.interlaced);
    }

    #[must_use]
    #[inline(always)]
    pub fn vram_read(&self, x: usize, y: usize) -> u16 {
        self.vram[VRAM_WIDTH * y + x]
    }

    #[inline(always)]
    pub fn vram_write(&mut self, x: usize, y: usize, data: u16) {
        let index = VRAM_WIDTH * y + x;
        if self.ctx.preserve_masked_pixels && (self.vram[index] & 0x8000) != 0 {
            return;
        }

        self.vram[index] = data | (u16::from(self.ctx.force_set_masked_bit) << 15);
    }

    pub fn vram_self_copy(&mut self, src: Vec2, dst: Vec2, size: Vec2) {
        let width = size.x as usize;
        let height = size.y as usize;
        if width == 0 || height == 0 {
            return;
        }

        // The common GP0 VRAM-copy path does not preserve destination mask
        // bits. Copy contiguous rows with memmove semantics instead of
        // issuing two method calls and recomputing coordinates per pixel.
        if !self.ctx.preserve_masked_pixels {
            let source_x = src.x as usize;
            let source_y = src.y as usize;
            let destination_x = dst.x as usize;
            let destination_y = dst.y as usize;
            let force_mask = self.ctx.force_set_masked_bit;
            if destination_y > source_y {
                for row in (0..height).rev() {
                    let source_start = (source_y + row) * VRAM_WIDTH + source_x;
                    let destination_start = (destination_y + row) * VRAM_WIDTH + destination_x;
                    self.vram.copy_within(source_start..source_start + width, destination_start);
                    if force_mask {
                        for pixel in &mut self.vram[destination_start..destination_start + width] {
                            *pixel |= 0x8000;
                        }
                    }
                }
            } else {
                for row in 0..height {
                    let source_start = (source_y + row) * VRAM_WIDTH + source_x;
                    let destination_start = (destination_y + row) * VRAM_WIDTH + destination_x;
                    self.vram.copy_within(source_start..source_start + width, destination_start);
                    if force_mask {
                        for pixel in &mut self.vram[destination_start..destination_start + width] {
                            *pixel |= 0x8000;
                        }
                    }
                }
            }
            return;
        }

        // Preserve-mask mode is destination-dependent and must keep the
        // original pixel-order semantics.
        for y in 0..height {
            for x in 0..width {
                let pixel = self.vram_read(src.x as usize + x, src.y as usize + y);
                self.vram_write(dst.x as usize + x, dst.y as usize + y, pixel);
            }
        }
    }

    pub fn produce_frame_buffer(&mut self) -> FrameBuffer {
        // Display is disabled or resolution is invalid
        if self.ctx.display_disabled {
            let mut black = self.take_frame_buffer(1, 1, false);
            black.rgba.fill(Color::BLACK);
            return black;
        }

        let (sx, sy, width, height, interlaced) = (
            self.ctx.display_vram_start.x as usize,
            self.ctx.display_vram_start.y as usize,
            self.ctx.display_width as usize,
            self.ctx.display_height as usize,
            self.ctx.interlaced,
        );

        let draw_odd = self.ctx.frame_counter & 1 != 0;

        match self.ctx.display_depth {
            utils::DisplayDepth::D15 => {
                if interlaced {
                    // Convert contiguous VRAM rows without per-pixel coordinate
                    // multiplies or repeated renderer method calls.
                    for y in (usize::from(draw_odd)..height).step_by(2) {
                        let source_start = (sy + y) * VRAM_WIDTH + sx;
                        let source = &self.vram[source_start..source_start + width];
                        let destination_start = y * width;
                        let destination = &mut self.frame.rgba[destination_start..destination_start + width];
                        for (output, pixel) in destination.iter_mut().zip(source.iter().copied()) {
                            *output = Color::new_5bit(pixel).with_full_alpha();
                        }
                    }
                } else {
                    for y in 0..height {
                        let source_start = (sy + y) * VRAM_WIDTH + sx;
                        let source = &self.vram[source_start..source_start + width];
                        let destination_start = y * 2 * width;
                        let destination = &mut self.frame.rgba[destination_start..destination_start + width];
                        for (output, pixel) in destination.iter_mut().zip(source.iter().copied()) {
                            *output = Color::new_5bit(pixel).with_full_alpha();
                        }

                        // Progressive PS1 output duplicates each scanline.
                        self.frame.rgba.copy_within(
                            destination_start..destination_start + width,
                            destination_start + width,
                        );
                    }
                }
            }
            utils::DisplayDepth::D24 => {
                if interlaced {
                    // Draw alternating odd/even lines every frame
                    for y in (usize::from(draw_odd)..height).step_by(2) {
                        let mut vram_x = 0;

                        // Write one full row
                        for x in (0..width).step_by(2) {
                            let w0 = u32::from(self.vram_read(sx + vram_x, sy + y));
                            let w1 = u32::from(self.vram_read(sx + vram_x + 1, sy + y));
                            let w2 = u32::from(self.vram_read(sx + vram_x + 2, sy + y));

                            let pixel0 = w0 | ((w1 & 0xFF) << 16);
                            let pixel1 = (w2 << 8) | (w1 >> 8);

                            let idx = y * width + x;

                            self.frame.rgba[idx] = Color::new_8bit(pixel0).with_full_alpha();
                            self.frame.rgba[idx + 1] = Color::new_8bit(pixel1).with_full_alpha();

                            vram_x += 3;
                        }
                    }
                } else {
                    for y in 0..height {
                        let base_y = y * 2;
                        let mut vram_x = 0;

                        // Write one full row
                        for x in (0..width).step_by(2) {
                            let w0 = u32::from(self.vram_read(sx + vram_x, sy + y));
                            let w1 = u32::from(self.vram_read(sx + vram_x + 1, sy + y));
                            let w2 = u32::from(self.vram_read(sx + vram_x + 2, sy + y));

                            let pixel0 = w0 | ((w1 & 0xFF) << 16);
                            let pixel1 = (w2 << 8) | (w1 >> 8);

                            let idx = base_y * width + x;

                            self.frame.rgba[idx] = Color::new_8bit(pixel0).with_full_alpha();
                            self.frame.rgba[idx + 1] = Color::new_8bit(pixel1).with_full_alpha();

                            vram_x += 3;
                        }

                        // Non interlaced displays have each row duplicated
                        let start = base_y * width;
                        let end = start + width;
                        self.frame.rgba.copy_within(start..end, end);
                    }
                }
            }
        }

        // Black out all the lines that lie outside the vertical range (bottom lines only)
        // This is not the correct way to do it and should be changed later, pixels outside the
        // range should blacked out with the frame being in the center
        let vrange = (self.ctx.display_ver_range as usize) * if interlaced { 2 } else { 1 };
        if height >= vrange {
            let starting_row = vrange * width * if interlaced { 1 } else { 2 };
            self.frame.rgba[starting_row..].fill(Color::BLACK);
        }

        if interlaced {
            // The opposite field belongs to the previous frame; keep the
            // canonical field history for 480i instead of recycling stale rows.
            self.frame.clone()
        } else {
            let replacement = self.take_frame_buffer(
                self.frame.resolution[0],
                self.frame.resolution[1],
                self.frame.is_interlaced,
            );
            std::mem::replace(&mut self.frame, replacement)
        }
    }

    #[must_use]
    pub fn produce_vram_framebuffer(&mut self) -> FrameBuffer {
        let (sx, sy, width, height) = (0, 0, VRAM_WIDTH, VRAM_HEIGHT);

        let mut vram_frame = self.take_frame_buffer(width, height, false);

        for y in 0..height {
            for x in 0..width {
                let pixel = self.vram_read(sx + x, sy + y);
                let index = y * width + x;
                vram_frame.rgba[index] = Color::new_5bit(pixel).with_full_alpha();
            }
        }

        vram_frame
    }

    // Don't reuse the rectangle drawer for this because this isn't affected by masked bit
    pub fn vram_quick_fill(&mut self, r: Vec2, side_x: i32, side_y: i32, color: Color) {
        // Dimensions are signed in GP0. Clamp both ends before usize casts.
        // This prevents negative/oversized fills from wrapping and panicking.
        let min_x = r.x.clamp(0, VRAM_WIDTH as i32) as usize;
        let min_y = r.y.clamp(0, VRAM_HEIGHT as i32) as usize;
        let max_x = r.x.saturating_add(side_x).clamp(0, VRAM_WIDTH as i32) as usize;
        let max_y = r.y.saturating_add(side_y).clamp(0, VRAM_HEIGHT as i32) as usize;

        let pixel = color.to_5bit(None);
        // Fill contiguous rows for better cache locality on low-end CPUs.
        if max_x > min_x {
            for y in min_y..max_y {
                let start = VRAM_WIDTH * y + min_x;
                let end = VRAM_WIDTH * y + max_x;
                self.vram[start..end].fill(pixel);
            }
        }
    }

    fn clip_rect(
        &self,
        min_x: i32,
        min_y: i32,
        max_x: i32,
        max_y: i32,
    ) -> Option<(usize, usize, usize, usize)> {
        // Don't draw large ass primitives
        if (max_x - min_x) > 1023 || (max_y - min_y) > 511 {
            return None;
        }

        let tl = self.ctx.drawing_area_top_left;
        let br = self.ctx.drawing_area_bottom_right;

        // Trivial reject
        if max_x < tl.x || min_x > br.x || max_y < tl.y || min_y > br.y {
            return None;
        }

        Some((
            min_x.max(tl.x) as usize,
            min_y.max(tl.y) as usize,
            max_x.min(br.x) as usize,
            max_y.min(br.y) as usize,
        ))
    }

    pub fn draw_rectangle<const SEMI_TRANS: bool>(
        &mut self,
        mut r: Vec2,
        side: Vec2,
        color: Color,
    ) {
        if side.x <= 0 || side.y <= 0 {
            return;
        }
        r += self.ctx.drawing_area_offset;

        let Some((min_x, min_y, max_x, max_y)) =
            self.clip_rect(r.x, r.y, r.x + side.x - 1, r.y + side.y - 1)
        else {
            return;
        };

        let preserve_mask = self.ctx.preserve_masked_pixels;
        let force_mask = self.ctx.force_set_masked_bit;
        let span = max_x - min_x + 1;

        // Flat opaque fills are extremely common in PS1 menus and 2D scenes.
        // Fill each contiguous row directly when no destination mask test is
        // required; the slow path remains for blending and mask preservation.
        if !SEMI_TRANS && !preserve_mask {
            let pixel = color.to_5bit(Some(force_mask));
            for y in min_y..=max_y {
                let start = y * VRAM_WIDTH + min_x;
                self.vram[start..start + span].fill(pixel);
            }
            return;
        }

        let transparency_weights = self.ctx.rect_texture.transparency_weights;
        for y in min_y..=max_y {
            for x in min_x..=max_x {
                let mut output = color;
                if SEMI_TRANS {
                    let old = self.vram_read(x, y);
                    output.blend_screen(Color::new_5bit(old), transparency_weights);
                }
                self.vram_write(x, y, output.to_5bit(Some(force_mask)));
            }
        }
    }

    pub fn draw_rectangle_textured<const SEMI_TRANS: bool, const BLEND: bool>(
        &mut self,
        mut r: Vec2,
        side: Vec2,
        color: Color,
        tex: &RectTextureOptions,
    ) {
        r += self.ctx.drawing_area_offset;

        let Some((min_x, min_y, max_x, max_y)) =
            self.clip_rect(r.x, r.y, r.x + side.x - 1, r.y + side.y - 1)
        else {
            return;
        };

        self.ctx.rect_texture.set_clut(tex.clut);

        for y in min_y..=max_y {
            for x in min_x..=max_x {
                let uv = tex.uv + Vec2::new(x as i32, y as i32) - r;
                let texel = self.ctx.rect_texture.get_texel(self, uv);
                if texel == 0 {
                    continue;
                }

                let mut tex_color = Color::new_5bit(texel);
                if BLEND {
                    tex_color.blend(color);
                }

                if SEMI_TRANS && (texel & 0x8000) != 0 {
                    let old = self.vram_read(x, y);
                    tex_color.blend_screen(
                        Color::new_5bit(old),
                        self.ctx.rect_texture.transparency_weights,
                    );
                }
                let mask = self.ctx.force_set_masked_bit.then_some(true);
                self.vram_write(x, y, tex_color.to_5bit(mask));
            }
        }
    }

    pub fn draw_line<const SEMI_TRANS: bool>(&mut self, mut l: [Vec2; 2], mono: Color) {
        l[0] += self.ctx.drawing_area_offset;
        l[1] += self.ctx.drawing_area_offset;

        let Some((x0, y0, x1, y1)) = self.clip_rect(l[0].x, l[0].y, l[1].x, l[1].y) else {
            return;
        };

        let x0 = x0 as i32;
        let x1 = x1 as i32;
        let y0 = y0 as i32;
        let y1 = y1 as i32;

        let dx = (x1 - x0).abs();
        let dy = -(y1 - y0).abs();

        let sx = if x0 < x1 { 1 } else { -1 };
        let sy = if y0 < y1 { 1 } else { -1 };

        let mut err = dx + dy;
        let mut x = x0;
        let mut y = y0;

        loop {
            let mut color = mono;

            if SEMI_TRANS {
                let old = self.vram_read(x as usize, y as usize);
                color.blend_screen(
                    Color::new_5bit(old),
                    self.ctx.rect_texture.transparency_weights,
                );
            }

            self.vram_write(
                x as usize,
                y as usize,
                color.to_5bit(Some(self.ctx.force_set_masked_bit)),
            );

            let e2 = 2 * err;
            if e2 >= dy {
                if x == x1 {
                    break;
                }
                err += dy;
                x += sx;
            }
            if e2 <= dx {
                if y == y1 {
                    break;
                }
                err += dx;
                y += sy;
            }
        }
    }

    pub fn draw_line_shaded<const SEMI_TRANS: bool>(
        &mut self,
        mut l: [Vec2; 2],
        shaded: [Color; 2],
    ) {
        l[0] += self.ctx.drawing_area_offset;
        l[1] += self.ctx.drawing_area_offset;

        let Some((x0, y0, x1, y1)) = self.clip_rect(l[0].x, l[0].y, l[1].x, l[1].y) else {
            return;
        };

        let x0 = x0 as i32;
        let x1 = x1 as i32;
        let y0 = y0 as i32;
        let y1 = y1 as i32;

        let dx = (x1 - x0).abs();
        let dy = -(y1 - y0).abs();

        let sx = if x0 < x1 { 1 } else { -1 };
        let sy = if y0 < y1 { 1 } else { -1 };

        let mut err = dx + dy;
        let mut x = x0;
        let mut y = y0;

        loop {
            let mut color = {
                let (num, denom) = if dx >= -dy {
                    ((x - x0).abs(), dx)
                } else {
                    ((y - y0).abs(), -dy)
                };

                if denom == 0 {
                    shaded[0]
                } else {
                    let inv = denom - num;
                    let red = (i32::from(shaded[0].r) * inv + i32::from(shaded[1].r) * num) / denom;
                    let green =
                        (i32::from(shaded[0].g) * inv + i32::from(shaded[1].g) * num) / denom;
                    let blue =
                        (i32::from(shaded[0].b) * inv + i32::from(shaded[1].b) * num) / denom;

                    Color {
                        r: red as u8,
                        g: green as u8,
                        b: blue as u8,
                        m: 0,
                    }
                }
            };

            if SEMI_TRANS {
                let old = self.vram_read(x as usize, y as usize);
                color.blend_screen(
                    Color::new_5bit(old),
                    self.ctx.rect_texture.transparency_weights,
                );
            }

            self.vram_write(
                x as usize,
                y as usize,
                color.to_5bit(Some(self.ctx.force_set_masked_bit)),
            );

            let e2 = 2 * err;
            if e2 >= dy {
                if x == x1 {
                    break;
                }
                err += dy;
                x += sx;
            }
            if e2 <= dx {
                if y == y1 {
                    break;
                }
                err += dx;
                y += sy;
            }
        }
    }

    pub fn draw_triangle<const SEMI_TRANS: bool>(&mut self, mut t: [Vec2; 3], mono: Color) {
        if needs_vertex_reordering(&t) {
            t.swap(0, 1);
        }

        t[0] += self.ctx.drawing_area_offset;
        t[1] += self.ctx.drawing_area_offset;
        t[2] += self.ctx.drawing_area_offset;

        let min_x = t[0].x.min(t[1].x).min(t[2].x);
        let min_y = t[0].y.min(t[1].y).min(t[2].y);
        let max_x = t[0].x.max(t[1].x).max(t[2].x);
        let max_y = t[0].y.max(t[1].y).max(t[2].y);

        let Some((min_x, min_y, max_x, max_y)) = self.clip_rect(min_x, min_y, max_x, max_y) else {
            return;
        };

        let start = Vec2::new(min_x as i32, min_y as i32);
        let (mut e1_row, a1, b1) = edge_function(start, t[0], t[1]);
        let (mut e2_row, a2, b2) = edge_function(start, t[1], t[2]);
        let (mut e3_row, a3, b3) = edge_function(start, t[2], t[0]);

        let bias1 = i32::from(!is_top_left(t[0], t[1]));
        let bias2 = i32::from(!is_top_left(t[1], t[2]));
        let bias3 = i32::from(!is_top_left(t[2], t[0]));

        for y in min_y..=max_y {
            let mut e1 = e1_row;
            let mut e2 = e2_row;
            let mut e3 = e3_row;

            for x in min_x..=max_x {
                if e1 >= bias1 && e2 >= bias2 && e3 >= bias3 {
                    let mut color = mono;

                    if SEMI_TRANS {
                        let old = self.vram_read(x, y);
                        color.blend_screen(
                            Color::new_5bit(old),
                            self.ctx.rect_texture.transparency_weights,
                        );
                    }

                    if self.ctx.rect_texture.dithering {
                        color.apply_dithering(x, y);
                    }

                    self.vram_write(x, y, color.to_5bit(Some(self.ctx.force_set_masked_bit)));
                }

                e1 += a1;
                e2 += a2;
                e3 += a3;
            }

            e1_row += b1;
            e2_row += b2;
            e3_row += b3;
        }
    }

    pub fn draw_triangle_shaded<const SEMI_TRANS: bool>(
        &mut self,
        mut t: [Vec2; 3],
        mut shaded: [Color; 3],
    ) {
        if needs_vertex_reordering(&t) {
            t.swap(0, 1);
            shaded.swap(0, 1);
        }

        t[0] += self.ctx.drawing_area_offset;
        t[1] += self.ctx.drawing_area_offset;
        t[2] += self.ctx.drawing_area_offset;

        let min_x = t[0].x.min(t[1].x).min(t[2].x);
        let min_y = t[0].y.min(t[1].y).min(t[2].y);
        let max_x = t[0].x.max(t[1].x).max(t[2].x);
        let max_y = t[0].y.max(t[1].y).max(t[2].y);

        let Some((min_x, min_y, max_x, max_y)) = self.clip_rect(min_x, min_y, max_x, max_y) else {
            return;
        };

        let start = Vec2::new(min_x as i32, min_y as i32);
        let (mut e1_row, a1, b1) = edge_function(start, t[0], t[1]);
        let (mut e2_row, a2, b2) = edge_function(start, t[1], t[2]);
        let (mut e3_row, a3, b3) = edge_function(start, t[2], t[0]);

        let bias1 = i32::from(!is_top_left(t[0], t[1]));
        let bias2 = i32::from(!is_top_left(t[1], t[2]));
        let bias3 = i32::from(!is_top_left(t[2], t[0]));

        let [c0, c1, c2] = shaded;

        let r_dx = a2 * i32::from(c0.r) + a3 * i32::from(c1.r) + a1 * i32::from(c2.r);
        let g_dx = a2 * i32::from(c0.g) + a3 * i32::from(c1.g) + a1 * i32::from(c2.g);
        let b_dx = a2 * i32::from(c0.b) + a3 * i32::from(c1.b) + a1 * i32::from(c2.b);

        let r_dy = b2 * i32::from(c0.r) + b3 * i32::from(c1.r) + b1 * i32::from(c2.r);
        let g_dy = b2 * i32::from(c0.g) + b3 * i32::from(c1.g) + b1 * i32::from(c2.g);
        let b_dy = b2 * i32::from(c0.b) + b3 * i32::from(c1.b) + b1 * i32::from(c2.b);

        let mut r_row =
            e2_row * i32::from(c0.r) + e3_row * i32::from(c1.r) + e1_row * i32::from(c2.r);
        let mut g_row =
            e2_row * i32::from(c0.g) + e3_row * i32::from(c1.g) + e1_row * i32::from(c2.g);
        let mut b_row =
            e2_row * i32::from(c0.b) + e3_row * i32::from(c1.b) + e1_row * i32::from(c2.b);

        let sum = e1_row + e2_row + e3_row;

        for y in min_y..=max_y {
            let mut e1 = e1_row;
            let mut e2 = e2_row;
            let mut e3 = e3_row;
            let mut r_num = r_row;
            let mut g_num = g_row;
            let mut b_num = b_row;

            for x in min_x..=max_x {
                if e1 >= bias1 && e2 >= bias2 && e3 >= bias3 {
                    let mut color = Color {
                        r: (r_num / sum) as u8,
                        g: (g_num / sum) as u8,
                        b: (b_num / sum) as u8,
                        m: 0,
                    };

                    if SEMI_TRANS {
                        let old = self.vram_read(x, y);
                        color.blend_screen(
                            Color::new_5bit(old),
                            self.ctx.rect_texture.transparency_weights,
                        );
                    }

                    if self.ctx.rect_texture.dithering {
                        color.apply_dithering(x, y);
                    }

                    self.vram_write(x, y, color.to_5bit(Some(self.ctx.force_set_masked_bit)));
                }

                e1 += a1;
                e2 += a2;
                e3 += a3;
                r_num += r_dx;
                g_num += g_dx;
                b_num += b_dx;
            }

            e1_row += b1;
            e2_row += b2;
            e3_row += b3;
            r_row += r_dy;
            g_row += g_dy;
            b_row += b_dy;
        }
    }

    pub fn draw_triangle_textured<const SEMI_TRANS: bool, const BLEND: bool>(
        &mut self,
        mut t: [Vec2; 3],
        mono: Color,
        mut tex: TextureOptions,
    ) {
        if needs_vertex_reordering(&t) {
            t.swap(0, 1);
            tex.uvs.swap(0, 1);
        }

        t[0] += self.ctx.drawing_area_offset;
        t[1] += self.ctx.drawing_area_offset;
        t[2] += self.ctx.drawing_area_offset;

        let min_x = t[0].x.min(t[1].x).min(t[2].x);
        let min_y = t[0].y.min(t[1].y).min(t[2].y);
        let max_x = t[0].x.max(t[1].x).max(t[2].x);
        let max_y = t[0].y.max(t[1].y).max(t[2].y);

        let Some((min_x, min_y, max_x, max_y)) = self.clip_rect(min_x, min_y, max_x, max_y) else {
            return;
        };

        let start = Vec2::new(min_x as i32, min_y as i32);
        let (mut e1_row, a1, b1) = edge_function(start, t[0], t[1]);
        let (mut e2_row, a2, b2) = edge_function(start, t[1], t[2]);
        let (mut e3_row, a3, b3) = edge_function(start, t[2], t[0]);

        let bias1 = i32::from(!is_top_left(t[0], t[1]));
        let bias2 = i32::from(!is_top_left(t[1], t[2]));
        let bias3 = i32::from(!is_top_left(t[2], t[0]));

        let [uv0, uv1, uv2] = tex.uvs;

        let u_dx = a2 * uv0.x + a3 * uv1.x + a1 * uv2.x;
        let v_dx = a2 * uv0.y + a3 * uv1.y + a1 * uv2.y;
        let u_dy = b2 * uv0.x + b3 * uv1.x + b1 * uv2.x;
        let v_dy = b2 * uv0.y + b3 * uv1.y + b1 * uv2.y;

        let mut u_row = e2_row * uv0.x + e3_row * uv1.x + e1_row * uv2.x;
        let mut v_row = e2_row * uv0.y + e3_row * uv1.y + e1_row * uv2.y;

        let sum = e1_row + e2_row + e3_row;

        for y in min_y..=max_y {
            let mut e1 = e1_row;
            let mut e2 = e2_row;
            let mut e3 = e3_row;
            let mut u_num = u_row;
            let mut v_num = v_row;

            for x in min_x..=max_x {
                if e1 >= bias1 && e2 >= bias2 && e3 >= bias3 {
                    let texel = tex
                        .texture
                        .get_texel(self, Vec2::new(u_num / sum, v_num / sum));

                    // Fully black texels are ignored
                    if texel != 0 {
                        let mut color = Color::new_5bit(texel);
                        if BLEND {
                            color.blend(mono);
                        }

                        if SEMI_TRANS && (texel & 0x8000) != 0 {
                            let old = self.vram_read(x, y);
                            color.blend_screen(
                                Color::new_5bit(old),
                                tex.texture.transparency_weights,
                            );
                        }

                        if tex.texture.dithering {
                            color.apply_dithering(x, y);
                        }

                        self.vram_write(
                            x,
                            y,
                            color.to_5bit(self.ctx.force_set_masked_bit.then_some(true)),
                        );
                    }
                }

                e1 += a1;
                e2 += a2;
                e3 += a3;
                u_num += u_dx;
                v_num += v_dx;
            }

            e1_row += b1;
            e2_row += b2;
            e3_row += b3;
            u_row += u_dy;
            v_row += v_dy;
        }
    }

    pub fn draw_triangle_textured_shaded<const SEMI_TRANS: bool, const BLEND: bool>(
        &mut self,
        mut t: [Vec2; 3],
        mut shaded: [Color; 3],
        mut tex: TextureOptions,
    ) {
        if needs_vertex_reordering(&t) {
            t.swap(0, 1);
            shaded.swap(0, 1);
            tex.uvs.swap(0, 1);
        }

        t[0] += self.ctx.drawing_area_offset;
        t[1] += self.ctx.drawing_area_offset;
        t[2] += self.ctx.drawing_area_offset;

        let min_x = t[0].x.min(t[1].x).min(t[2].x);
        let min_y = t[0].y.min(t[1].y).min(t[2].y);
        let max_x = t[0].x.max(t[1].x).max(t[2].x);
        let max_y = t[0].y.max(t[1].y).max(t[2].y);

        let Some((min_x, min_y, max_x, max_y)) = self.clip_rect(min_x, min_y, max_x, max_y) else {
            return;
        };

        let start = Vec2::new(min_x as i32, min_y as i32);
        let (mut e1_row, a1, b1) = edge_function(start, t[0], t[1]);
        let (mut e2_row, a2, b2) = edge_function(start, t[1], t[2]);
        let (mut e3_row, a3, b3) = edge_function(start, t[2], t[0]);

        let bias1 = i32::from(!is_top_left(t[0], t[1]));
        let bias2 = i32::from(!is_top_left(t[1], t[2]));
        let bias3 = i32::from(!is_top_left(t[2], t[0]));

        let [c0, c1, c2] = shaded;

        let r_dx = a2 * i32::from(c0.r) + a3 * i32::from(c1.r) + a1 * i32::from(c2.r);
        let g_dx = a2 * i32::from(c0.g) + a3 * i32::from(c1.g) + a1 * i32::from(c2.g);
        let b_dx = a2 * i32::from(c0.b) + a3 * i32::from(c1.b) + a1 * i32::from(c2.b);

        let r_dy = b2 * i32::from(c0.r) + b3 * i32::from(c1.r) + b1 * i32::from(c2.r);
        let g_dy = b2 * i32::from(c0.g) + b3 * i32::from(c1.g) + b1 * i32::from(c2.g);
        let b_dy = b2 * i32::from(c0.b) + b3 * i32::from(c1.b) + b1 * i32::from(c2.b);

        let mut r_row =
            e2_row * i32::from(c0.r) + e3_row * i32::from(c1.r) + e1_row * i32::from(c2.r);
        let mut g_row =
            e2_row * i32::from(c0.g) + e3_row * i32::from(c1.g) + e1_row * i32::from(c2.g);
        let mut b_row =
            e2_row * i32::from(c0.b) + e3_row * i32::from(c1.b) + e1_row * i32::from(c2.b);

        let [uv0, uv1, uv2] = tex.uvs;

        let u_dx = a2 * uv0.x + a3 * uv1.x + a1 * uv2.x;
        let v_dx = a2 * uv0.y + a3 * uv1.y + a1 * uv2.y;
        let u_dy = b2 * uv0.x + b3 * uv1.x + b1 * uv2.x;
        let v_dy = b2 * uv0.y + b3 * uv1.y + b1 * uv2.y;

        let mut u_row = e2_row * uv0.x + e3_row * uv1.x + e1_row * uv2.x;
        let mut v_row = e2_row * uv0.y + e3_row * uv1.y + e1_row * uv2.y;

        let sum = e1_row + e2_row + e3_row;

        for y in min_y..=max_y {
            let mut e1 = e1_row;
            let mut e2 = e2_row;
            let mut e3 = e3_row;
            let mut r_num = r_row;
            let mut g_num = g_row;
            let mut b_num = b_row;
            let mut u_num = u_row;
            let mut v_num = v_row;

            for x in min_x..=max_x {
                if e1 >= bias1 && e2 >= bias2 && e3 >= bias3 {
                    let texel = tex
                        .texture
                        .get_texel(self, Vec2::new(u_num / sum, v_num / sum));
                    // Fully black texels are ignored
                    if texel != 0 {
                        let mut color = Color::new_5bit(texel);
                        if BLEND {
                            color.blend(Color {
                                r: (r_num / sum) as u8,
                                g: (g_num / sum) as u8,
                                b: (b_num / sum) as u8,
                                m: 0,
                            });
                        }

                        if SEMI_TRANS && (texel >> 15) & 1 == 1 {
                            let old = self.vram_read(x, y);
                            color.blend_screen(
                                Color::new_5bit(old),
                                tex.texture.transparency_weights,
                            );
                        }

                        if tex.texture.dithering {
                            color.apply_dithering(x, y);
                        }

                        self.vram_write(
                            x,
                            y,
                            color.to_5bit(self.ctx.force_set_masked_bit.then_some(true)),
                        );
                    }
                }

                e1 += a1;
                e2 += a2;
                e3 += a3;
                r_num += r_dx;
                g_num += g_dx;
                b_num += b_dx;
                u_num += u_dx;
                v_num += v_dx;
            }
            e1_row += b1;
            e2_row += b2;
            e3_row += b3;
            r_row += r_dy;
            g_row += g_dy;
            b_row += b_dy;
            u_row += u_dy;
            v_row += v_dy;
        }
    }
}


#[cfg(test)]
mod performance_path_tests {
    use super::{Renderer, VRAM_WIDTH};
    use crate::utils::Color;
    use crate::vec2::Vec2;

    #[test]
    fn opaque_rectangle_row_fill_sets_every_pixel_and_force_mask() {
        let mut renderer = Renderer::default();
        renderer.ctx.drawing_area_bottom_right = Vec2::new(15, 15);
        renderer.ctx.force_set_masked_bit = true;
        let color = Color { r: 248, g: 64, b: 32, m: 0 };

        renderer.draw_rectangle::<false>(Vec2::new(3, 4), Vec2::new(5, 3), color);
        let expected = color.to_5bit(Some(true));

        for y in 4..7 {
            for x in 3..8 {
                assert_eq!(renderer.vram_read(x, y), expected);
            }
        }
        assert_eq!(renderer.vram_read(2, 4), 0);
        assert_eq!(renderer.vram_read(8, 4), 0);
    }

    #[test]
    fn opaque_rectangle_respects_preserved_destination_mask_bits() {
        let mut renderer = Renderer::default();
        renderer.ctx.drawing_area_bottom_right = Vec2::new(15, 15);
        renderer.ctx.preserve_masked_pixels = true;
        renderer.vram_write(4, 4, 0x8001);
        renderer.draw_rectangle::<false>(
            Vec2::new(4, 4),
            Vec2::new(2, 1),
            Color { r: 255, g: 0, b: 0, m: 0 },
        );

        assert_eq!(renderer.vram_read(4, 4), 0x8001);
        assert_ne!(renderer.vram_read(5, 4), 0);
    }

    #[test]
    fn vram_copy_handles_vertical_overlap_and_force_mask() {
        let mut renderer = Renderer::default();
        for y in 0..3 {
            for x in 0..4 {
                renderer.vram_write(x, y, (y * 16 + x + 1) as u16);
            }
        }
        renderer.ctx.force_set_masked_bit = true;

        // Destination is below and overlaps the source. Rows must be copied
        // bottom-up, as in memmove, or the second source row would be lost.
        renderer.vram_self_copy(Vec2::new(0, 0), Vec2::new(0, 1), Vec2::new(4, 2));
        for x in 0..4 {
            assert_eq!(renderer.vram_read(x, 1), 0x8000 | (x + 1) as u16);
            assert_eq!(renderer.vram_read(x, 2), 0x8000 | (16 + x + 1) as u16);
        }
    }

    #[test]
    fn vram_copy_fast_path_matches_row_major_non_overlapping_copy() {
        let mut renderer = Renderer::default();
        for y in 0..4 {
            for x in 0..8 {
                renderer.vram_write(x, y, (y * 16 + x) as u16);
            }
        }
        renderer.vram_self_copy(Vec2::new(1, 1), Vec2::new(3, 0), Vec2::new(3, 3));
        for y in 0..3 {
            for x in 0..3 {
                assert_eq!(renderer.vram_read(3 + x, y), ((y + 1) * 16 + (x + 1)) as u16);
            }
        }
    }

    #[test]
    fn row_copy_uses_the_expected_vram_stride() {
        assert_eq!(VRAM_WIDTH, 1024);
    }
}
