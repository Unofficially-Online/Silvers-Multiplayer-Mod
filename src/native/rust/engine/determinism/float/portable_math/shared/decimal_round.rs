//! Integer-only scaling and single rounding of the saved-value significand.

/// 10^1130 shifted by 60 bits fits in the C reader's 132 words.
const LIMBS: usize = 132;

/// Nonnegative integer in little-endian limbs, normalized after each operation.
struct Integer {
    /// A zero has no significant words.
    used: usize,
    /// Only the first used words participate in arithmetic.
    words: [u32; LIMBS],
}

impl Integer {
    /// Allocate a zero, with room for a product or a division remainder.
    fn zero() -> Self {
        Self { used: 0, words: [0; LIMBS] }
    }

    /// Discard high zero words.
    fn trim(&mut self) {
        while self.used != 0 && self.words[self.used - 1] == 0 {
            self.used -= 1;
        }
    }

    /// Position just past the top set bit, or zero.
    fn bits(&self) -> i32 {
        if self.used == 0 {
            return 0;
        }
        (32 * self.used) as i32 - self.words[self.used - 1].leading_zeros() as i32
    }

    /// Read one bit, treating absent limbs as zero.
    fn bit(&self, index: i32) -> bool {
        let i = index as usize;
        i / 32 < self.used && self.words[i / 32] >> (i % 32) & 1 != 0
    }

    /// Append a digit of the given radix, carrying through the significant words.
    fn append(&mut self, radix: u32, digit: u32) {
        let mut carry = u64::from(digit);
        for word in &mut self.words[..self.used] {
            let t = u64::from(*word) * u64::from(radix) + carry;
            *word = t as u32;
            carry = t >> 32;
        }
        if carry != 0 && self.used < LIMBS {
            self.words[self.used] = carry as u32;
            self.used += 1;
        }
    }

    /// Form the decimal scale in groups of nine digits.
    fn power(exponent: u32) -> Self {
        let mut value = Self::zero();
        value.append(10, 1);
        for _ in 0..exponent / 9 {
            value.append(1_000_000_000, 0);
        }
        value.append(10_u32.pow(exponent % 9), 0);
        value
    }

    /// Multiply by the nonnegative power of ten for an integral input.
    fn product(&self, scale: &Self) -> Self {
        let mut result = Self::zero();
        result.used = self.used + scale.used;
        for (i, &a) in self.words[..self.used].iter().enumerate() {
            let mut carry = 0;
            for (j, &b) in scale.words[..scale.used].iter().enumerate() {
                let t = u64::from(a) * u64::from(b) + u64::from(result.words[i + j]) + carry;
                result.words[i + j] = t as u32;
                carry = t >> 32;
            }
            result.words[i + scale.used] = carry as u32;
        }
        result.trim();
        result
    }

    /// Shift left to align the operands for long division.
    fn shift(&mut self, shift: i32) {
        let words = shift as usize / 32;
        let bits = shift % 32;
        self.words[self.used + words] = 0;
        for i in (0..self.used).rev() {
            if bits != 0 {
                self.words[i + words + 1] |= self.words[i] >> (32 - bits);
            }
            self.words[i + words] = self.words[i] << bits;
        }
        self.words[..words].fill(0);
        self.used += words + 1;
        self.trim();
    }

    /// Move the divisor down by one binary place.
    fn halve(&mut self) {
        for i in 0..self.used {
            let high = if i + 1 < self.used { self.words[i + 1] << 31 } else { 0 };
            self.words[i] = self.words[i] >> 1 | high;
        }
        self.trim();
    }

    /// Try one quotient bit, leaving the remainder untouched if the divisor is larger.
    fn subtract(&mut self, divisor: &Self) -> bool {
        if self.used < divisor.used
            || (self.used == divisor.used
                && self.words[..self.used].iter().rev().lt(divisor.words[..divisor.used].iter().rev()))
        {
            return false;
        }
        let mut borrow = 0;
        for i in 0..self.used {
            let other = if i < divisor.used { divisor.words[i] } else { 0 };
            let diff = u64::from(self.words[i]).wrapping_sub(u64::from(other)).wrapping_sub(borrow);
            self.words[i] = diff as u32;
            borrow = diff >> 63;
        }
        self.trim();
        true
    }

    /// Divide the scaled mantissa, keeping the remainder for ties.
    fn divide(&mut self, mut divisor: Self) -> Self {
        let top = (self.bits() - divisor.bits()).max(0);
        let mut quotient = Self::zero();
        quotient.used = top as usize / 32 + 1;
        divisor.shift(top);
        for i in (0..=top as usize).rev() {
            if self.subtract(&divisor) {
                quotient.words[i / 32] |= 1 << (i % 32);
            }
            divisor.halve();
        }
        quotient.trim();
        quotient
    }
}

/// Width-dependent bounds for conversion directly to the destination format.
pub(super) struct Format {
    /// Precision including the hidden bit.
    precision: i32,
    /// Largest normal binary exponent, also the bias.
    bias: i32,
    /// First decimal exponent known to overflow.
    overflow: i64,
    /// Smallest decimal magnitude worth converting.
    underflow: i64,
}

/// Binary32 reader.
pub(super) const SINGLE: Format = Format { precision: 24, bias: 127, overflow: 39, underflow: -46 };
/// Binary64 reader.
pub(super) const DOUBLE: Format = Format { precision: 53, bias: 1023, overflow: 309, underflow: -324 };

impl Format {
    /// Exponent of all ones and zero fraction.
    fn infinity(&self) -> u64 {
        ((2 * self.bias + 1) as u64) << (self.precision - 1)
    }

    /// Round an integer times a power of two to nearest, with ties going to the even significand.
    fn round(&self, m: &Integer, power: i32, sticky: bool) -> u64 {
        let len = m.bits();
        let leading = len - 1 + power;
        let mut lsb = leading.max(1 - self.bias) - self.precision + 1;
        let shift = lsb - power;
        let mut q = 0_u64;
        for i in (shift.max(0)..len).rev() {
            q = (q << 1) | u64::from(m.bit(i));
        }
        if shift <= 0 {
            q <<= -shift;
        } else {
            let half = m.bit(shift - 1);
            let below = sticky || (0..(shift - 1).min(len)).any(|i| m.bit(i));
            if half && (below || q & 1 != 0) {
                q += 1;
            }
            if q >> self.precision != 0 {
                q >>= 1;
                lsb += 1;
            }
        }
        let one = 1_u64 << (self.precision - 1);
        if q < one {
            return q;
        }
        let exponent = lsb + self.precision - 1;
        if exponent > self.bias {
            return self.infinity();
        }
        (((exponent + self.bias) as u64) << (self.precision - 1)) | (q - one)
    }

    /// Scale the significant decimal digits, preserving three extra quotient bits and the remainder.
    pub(super) fn magnitude(&self, digits: &[u8], exponent: i64, sticky: bool) -> u64 {
        let magnitude = digits.len() as i64 + exponent;
        if digits.is_empty() {
            return 0;
        }
        if magnitude > self.overflow {
            return self.infinity();
        }
        if magnitude < self.underflow {
            return 0;
        }
        let mut value = Integer::zero();
        for &digit in digits {
            value.append(10, u32::from(digit));
        }
        let scale = Integer::power(exponent.unsigned_abs() as u32);
        if exponent >= 0 {
            return self.round(&value.product(&scale), 0, sticky);
        }
        let extra = (scale.bits() - value.bits() + self.precision + 3).max(0);
        value.shift(extra);
        let quotient = value.divide(scale);
        self.round(&quotient, -extra, sticky || value.used != 0)
    }
}
