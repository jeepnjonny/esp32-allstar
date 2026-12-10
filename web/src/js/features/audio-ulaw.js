/**
 * Convert recorded audio to the node's own format: 8 kHz mono mu-law,
 * peak at -3 dBFS. Done in the browser, so the node only receives bytes it
 * can play.
 */

/** mu-law byte -> sample in -1..1 (G.711, same table as the node's ulaw_decode). */
export const ULAW_TO_FLOAT = new Float32Array(256).map((_, code) => {
  const u = ~code & 0xff;
  const exponent = (u >> 4) & 7;
  const value = ((((u & 0x0f) << 3) + 132) << exponent) - 132;
  return (u & 0x80 ? -value : value) / 32768;
});

/** Encode one 16-bit sample as a mu-law byte. */
function linearToMuLaw(sample) {
  let value = Math.max(-32635, Math.min(32635, Math.round(sample)));
  const sign = value < 0 ? 0x80 : 0;
  if (value < 0) value = -value;
  value += 0x84;

  let exponent = 7;
  for (let mask = 0x4000; !(value & mask) && exponent > 0; mask >>= 1) exponent--;

  return ~(sign | (exponent << 4) | ((value >> (exponent + 3)) & 0x0f)) & 0xff;
}

/**
 * Decode any audio file the browser can play, resample to 8 kHz mono,
 * normalise to -3 dBFS and return mu-law bytes.
 *
 * @param {File} file
 * @param {number} maxSeconds  reject longer recordings
 */
export async function fileToMuLaw(file, maxSeconds) {
  const audioContext = new (window.AudioContext || window.webkitAudioContext)();

  let decoded;
  try {
    decoded = await audioContext.decodeAudioData(await file.arrayBuffer());
  } catch {
    throw new Error("Can't read that file as audio");
  } finally {
    audioContext.close();
  }

  if (decoded.duration > maxSeconds) {
    throw new Error(`Too long: ${decoded.duration.toFixed(1)} s, at most ${maxSeconds} s`);
  }

  const offline = new OfflineAudioContext(1, Math.max(1, Math.ceil(decoded.duration * 8000)), 8000);
  const source = offline.createBufferSource();
  source.buffer = decoded;
  source.connect(offline.destination);
  source.start();

  const samples = (await offline.startRendering()).getChannelData(0);

  let peak = 0;
  for (const sample of samples) peak = Math.max(peak, Math.abs(sample));

  const gain = peak > 0 ? 0.708 * 32767 / peak : 0;
  const bytes = new Uint8Array(samples.length);
  for (let i = 0; i < samples.length; i++) bytes[i] = linearToMuLaw(samples[i] * gain);
  return bytes;
}
