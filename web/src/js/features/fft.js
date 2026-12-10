/**
 * A small radix-2 FFT for the spectrum tile. Tables are built once per size,
 * so each transform is only additions and multiplications.
 */

/**
 * @param {number} size  power of two
 * @returns {{ size: number, magnitudesDb: (samples: Float32Array, out: Float32Array) => void }}
 */
export function createFft(size) {
  const bits = Math.log2(size);
  const cos = new Float32Array(size / 2);
  const sin = new Float32Array(size / 2);
  const hann = new Float32Array(size);
  const reversed = new Uint16Array(size);
  const real = new Float32Array(size);
  const imag = new Float32Array(size);

  for (let i = 0; i < size / 2; i++) {
    cos[i] = Math.cos(2 * Math.PI * i / size);
    sin[i] = Math.sin(2 * Math.PI * i / size);
  }
  for (let i = 0; i < size; i++) {
    hann[i] = 0.5 - 0.5 * Math.cos(2 * Math.PI * i / size);
    for (let bit = 0; bit < bits; bit++) reversed[i] |= ((i >> bit) & 1) << (bits - 1 - bit);
  }
  // A full-scale sine then reads 0 dBFS: its peak bin is amplitude * sum / 2.
  const sineGain = hann.reduce((sum, value) => sum + value, 0) / 2;

  /** Hann-windowed spectrum of `size` samples in -1..1, as dBFS per bin (size / 2 of them). */
  function magnitudesDb(samples, out) {
    for (let i = 0; i < size; i++) {
      real[reversed[i]] = samples[i] * hann[i];
      imag[reversed[i]] = 0;
    }

    for (let length = 2; length <= size; length <<= 1) {
      const half = length >> 1;
      const step = size / length;
      for (let start = 0; start < size; start += length) {
        for (let k = 0; k < half; k++) {
          const wr = cos[k * step], wi = -sin[k * step];
          const a = start + k, b = a + half;
          const tr = real[b] * wr - imag[b] * wi;
          const ti = real[b] * wi + imag[b] * wr;
          real[b] = real[a] - tr; imag[b] = imag[a] - ti;
          real[a] += tr; imag[a] += ti;
        }
      }
    }

    for (let i = 0; i < size / 2; i++) {
      out[i] = 20 * Math.log10(Math.max(Math.hypot(real[i], imag[i]) / sineGain, 1e-9));
    }
  }

  return { size, magnitudesDb };
}

/**
 * Strongest bin in [fromBin, toBin], refined by a parabola through it and
 * its neighbours, so a 100 Hz tone reads 100.0 Hz even between 3.9 Hz bins.
 * @returns {{ bin: number, db: number }}  bin is fractional
 */
export function findPeak(db, fromBin, toBin) {
  let best = fromBin;
  for (let i = fromBin; i <= toBin; i++) if (db[i] > db[best]) best = i;
  if (best === 0 || best === db.length - 1) return { bin: best, db: db[best] };

  const left = db[best - 1], middle = db[best], right = db[best + 1];
  const curve = left - 2 * middle + right;
  if (curve >= 0) return { bin: best, db: middle };

  const offset = 0.5 * (left - right) / curve;
  return { bin: best + offset, db: middle - 0.25 * (left - right) * offset };
}
