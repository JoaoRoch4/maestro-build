// exit.mts under node:test (npm test).
import assert from 'node:assert/strict'
import { test } from 'node:test'

import { exitKind, INTERRUPTED, REFUSED } from './exit.mts'

test('the codes are src/reporter.h\'s', () => {
  assert.equal(REFUSED, 2)
  assert.equal(INTERRUPTED, 130)
})

test('each code says what it means', () => {
  assert.equal(exitKind(0), 'ok')
  assert.equal(exitKind(REFUSED), 'refused')
  assert.equal(exitKind(INTERRUPTED), 'interrupted')
  assert.equal(exitKind(1), 'failed')
  assert.equal(exitKind(137), 'failed')
})
