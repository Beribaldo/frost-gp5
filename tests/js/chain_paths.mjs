// The routes the chain's selectors make (web/chain_paths.js), as the board draws them under the blocks.
import assert from 'node:assert/strict';
import { chainPaths, railLevels, SPLIT, RAINSEL, LINESEL, IN, OUT } from '../../web/chain_paths.js';
const AMP = 45, CAB = 3, DLY = 42, REV = 19, COMP = 29;

// No selector: no lanes, no routes.
assert.deepEqual(chainPaths([COMP, AMP, CAB, DLY]), { lanes: [null, null, null, null], arcs: [] });
// Two amps: A before the SPLIT, B after it from the clean guitar, joined by the RAINSEL; the shared blocks after it.
{
  const { lanes, arcs } = chainPaths([COMP, AMP, CAB, SPLIT, AMP, CAB, RAINSEL, DLY, REV]);
  assert.deepEqual(lanes, ['A', 'A', 'A', null, 'B', 'B', 'A+B', null, null]);
  assert.deepEqual(arcs, [{ from: IN, to: 4, kind: 'clean', label: 'B' }, { from: 3, to: 6, kind: 'a', label: 'A' }]);
}
// Without a join, A and B meet at the output; a SPLIT last starts an empty path B.
assert.deepEqual(chainPaths([AMP, SPLIT, AMP]).arcs, [{ from: IN, to: 2, kind: 'clean', label: 'B' }, { from: 1, to: OUT, kind: 'a', label: 'A' }]);
assert.deepEqual(chainPaths([AMP, SPLIT]).arcs.map(a => a.to), [OUT, OUT]);
// A second SPLIT before a join: A + B are the new path A, and B starts again.
{
  const { lanes, arcs } = chainPaths([AMP, SPLIT, AMP, SPLIT, DLY]);
  assert.deepEqual(lanes, ['A', null, 'B', null, 'B']);
  assert.deepEqual(arcs.filter(a => a.kind === 'a').map(a => [a.from, a.to]), [[1, 3], [3, OUT]]);
  assert.deepEqual(arcs.filter(a => a.kind === 'clean').map(a => a.to), [2, 4]);
}
// A later SPLIT after a join: everything before it is path A again.
assert.deepEqual(chainPaths([AMP, SPLIT, AMP, RAINSEL, CAB, SPLIT, DLY]).lanes, ['A', null, 'B', 'A+B', 'A', null, 'B']);
// RAINSEL on its own: the clean guitar (DRY) from the input; LINESEL: its send to the output.
assert.deepEqual(chainPaths([COMP, AMP, RAINSEL, LINESEL, DLY]), {
  lanes: [null, null, null, null, null],
  arcs: [{ from: IN, to: 2, kind: 'dry', label: 'DRY' }, { from: 3, to: OUT, kind: 'out', label: 'OUT' }],
});
// Rails: overlapping routes stack (the shorter nearer the blocks), routes apart share a level.
{
  const { arcs } = chainPaths([COMP, AMP, CAB, SPLIT, AMP, CAB, RAINSEL, LINESEL, REV]);
  const levels = railLevels(arcs, 9);
  const at = kind => levels[arcs.findIndex(a => a.kind === kind)];
  assert.equal(at('a'), 0); assert.equal(at('clean'), 1); assert.equal(at('out'), 0);
}
assert.deepEqual(railLevels([], 3), []);
console.log('chain paths ok');
