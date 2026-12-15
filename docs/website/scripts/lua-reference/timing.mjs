const duration = ['milliseconds', 'Finite nonnegative duration in game milliseconds. Fractions are allowed.'];
const timer = ['timer', 'A timer from the current game.'];

function entry(name, aliases, args, params, description, returns, exampleId, exampleSetup, exampleResult) {
  return {
    description, returns, params, exampleId, exampleSetup, exampleResult,
    signatures: [name, `mv.${name}`, ...aliases].map((call) => `${call}(${args})`),
  };
}

function clock(name, alias, description, returns) {
  return entry(name, [alias], '', [], description, returns, 'movement-time',
    'Run the movement example headless, then add a clock reading inside the process body.',
    'Both movers travel the same distance. The logical clock is independent of their activation rates.');
}

function timerEntry(name, args, params, description, returns) {
  const procedure = `timer_${name}`;
  const aliases = [`mv.timer.${name}`];
  const detail = entry(procedure, aliases, args, params, description, returns, 'movement-time',
    'In the movement example, create a timer with `local t = mv.timer.create(100)` before the first activation. Read it in a process.',
    'After six executed ticks at 60 Hz, `t:finished()` is true unless the timer was paused or reset.');
  if (name !== 'create') detail.signatures.push(`timer:${name}(${args.replace(/^timer(?:, )?/, '')})`);
  return detail;
}

export default {
  'platform/game_ticks': clock('game_ticks', 'mv.time.ticks', 'Read the number of executed scheduler ticks.', 'A nonnegative integer. The first Lua process activation is on tick one.'),
  'platform/game_time_ms': clock('game_time_ms', 'mv.time.game_ms', 'Read logical time since the game context started.', 'Milliseconds, including fractions. Planning and rendering do not advance it.'),
  'platform/time_ms': clock('time_ms', 'mv.time.ms', 'Read the monotonic wall clock with an unspecified origin.', 'Milliseconds, including fractions. Does not require a game or device.'),
  'processes/wait': entry('wait', ['mv.process.wait', 'process.wait'], 'milliseconds', [duration],
    'Yield the current process until a logical deadline and the next eligible activation.',
    'No return value. Zero still yields until the next eligible activation.', 'movement-time',
    'Add `mv.wait(100)` before a mover starts and compare its start tick with the other mover.',
    'The waiting mover skips at least six ticks and resumes on its normal cadence.'),
  'timer/timer_create': timerEntry('create', 'milliseconds', [duration], 'Start a one-shot logical timer.', 'A managed timer handle. Zero duration starts finished.'),
  'timer/timer_elapsed': timerEntry('elapsed', 'timer', [timer], 'Read how long the timer has run.', 'Elapsed milliseconds, up to the configured duration.'),
  'timer/timer_remaining': timerEntry('remaining', 'timer', [timer], 'Read how much time is left.', 'Nonnegative milliseconds.'),
  'timer/timer_finished': timerEntry('finished', 'timer', [timer], 'Check whether the timer reached its deadline.', 'True once the timer expires. The query does not consume expiration.'),
  'timer/timer_reset': timerEntry('reset', 'timer, milliseconds?', [timer, duration], 'Restart and clear pause. Omit the duration to reuse it.', 'No return value.'),
  'timer/timer_pause': timerEntry('pause', 'timer', [timer], 'Freeze elapsed time. Finished timers stay finished.', 'No return value.'),
  'timer/timer_resume': timerEntry('resume', 'timer', [timer], 'Continue a paused timer without catching up.', 'No return value.'),
  'timer/timer_paused': timerEntry('paused', 'timer', [timer], 'Check whether elapsed time is frozen by an explicit pause.', 'True if paused. Finished timers are never paused.'),
};
