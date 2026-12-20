// Runs inside the supplied WebAudio graph during the Vita asset build.
// Keep the texture of the recording behind a high, open vowel.
function cutVoice(long, alternate = false, at = 0, pitch = 1, gain = 1) {
  const d = long ? 1.17 : alternate ? .39 : .34;
  const rate = (alternate ? .94 : 1.0) * pitch;
  const from = alternate ? .31 : .035;
  if (!cry(null, {at, from, rate, len: d * rate, scoop: .84, attack: .023,
      fade: d * .38, fall: .74, lp: 3900, wet: .17, vol: .055 * gain}))
    throw Error('Missing recorded voice');
  vox(null, {
    at, dur: d, f0: (alternate ? 950 : 1010) * pitch, fs: 1.28,
    pitch: long
      ? [[0,.82],[.085,1.33],[.28,1.25],[.51,1.30],[.84,1.15],[d,.81]]
      : [[0,.8],[.065,1.35],[d*.63,1.16],[d,.76]],
    vowels: [[0,'eo'],[.065,'a'],[d*.62,'a'],[d,'eo']],
    env: long
      ? [[.025,.65],[.105,1],[.38,.8],[.49,.62],[.57,.82],[.86,.51],[d,0]]
      : [[.018,.63],[.065,1],[d*.55,.76],[d*.78,.41],[d,0]],
    vib: 32, vibHz: 5.3, jit: 116, rasp: .57, drive: 1.65, breath: .29,
    lp: 4100, vol: .055 * gain, wet: .16
  });
}

function softVoice(sob) {
  // A single breath catches partway through a sob. Avoid repeated chirps.
  const d = sob ? .53 : .36;
  vox(null, {
    dur: d, f0: sob ? 990 : 1170, fs: 1.26,
    pitch: [[0,.85],[.075,1.12],[d*.54,.96],[d,.73]],
    vowels: [[0,'eu'],[d*.38,'eo'],[d,'eu']],
    env: sob
      ? [[.045,.85],[.135,.65],[.22,.13],[.28,.6],[.39,.39],[d,0]]
      : [[.06,.75],[.17,.54],[d,0]],
    vib: 35, vibHz: 5, jit: 95, rasp: .32, drive: 1.55, breath: .65,
    lp: 3600, vol: sob ? .055 : .05, wet: .1
  });
}

// Let the pitch follow the effort without the rapid on/off tremolo between cuts.
function strainVoice(rising) {
  vox(null, {
    dur: .94, f0: rising ? 885 : 940, fs: 1.23,
    pitch: rising
      ? [[0,.89],[.43,1.04],[.76,1.28],[.94,1.17]]
      : [[0,1.01],[.21,1.16],[.52,.98],[.94,.76]],
    vowels: [[0,'eu'],[.31,rising ? 'eu' : 'eo'],[.94,'eu']],
    env: rising
      ? [[.08,.46],[.5,.72],[.81,.87],[.94,0]]
      : [[.07,.59],[.28,.86],[.53,.61],[.94,0]],
    vib: 30, vibHz: 5.2, jit: 100, rasp: .28, drive: 1.55, breath: .38,
    lp: 3500, vol: rising ? .055 : .052, wet: .1
  });
}

function breathVoice(pant) {
  const d = pant ? .19 : .37;
  const count = pant ? 3 : 2;
  for (let i = 0; i < count; ++i) {
    vox(null, {
      at: i * (pant ? .23 : .45), dur: d,
      f0: (pant ? 1100 : 975) - 53 * i, fs: 1.15,
      pitch: [[0,.89],[.034,1.08],[d,.77]],
      vowels: [[0,'i'],[d*.35,'e'],[d,'eo']],
      env: [[.031,1],[d*.52,.55],[d,0]],
      vib: 21, vibHz: 6.1, jit: 65, rasp: .17, drive: 1.48,
      breath: pant ? .64 : .34, lp: pant ? 3500 : 2100,
      vol: pant ? .047 : .044, wet: pant ? .09 : .21
    });
  }
}

function renderVoice(kind) {
  switch (kind) {
    case 'yelp': cutVoice(false); break;
    case 'yelpAlt': cutVoice(false, true); break;
    case 'scream': cutVoice(true); break;
    case 'binYelp': cutVoice(false, true, 0, .90, .93); break;
    case 'binScream': cutVoice(true, true, 0, .93, .98); break;
    case 'screamChorus':
      for (const [i, pitch] of [.74, .89, 1.03, .81, .95].entries())
        cutVoice(true, i % 2 === 1, .05 + i * .105, pitch, .21);
      break;
    case 'pant': breathVoice(true); break;
    case 'muffled': breathVoice(false); break;
    case 'groan': strainVoice(true); break;
    case 'moan': strainVoice(false); break;
    case 'sob': softVoice(true); break;
    case 'whimper': softVoice(false); break;
    default: return false;
  }
  return true;
}
