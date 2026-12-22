import assert from 'node:assert/strict'
import { readFileSync } from 'node:fs'
import test from 'node:test'
import vm from 'node:vm'

const fromProject = file => readFileSync(new URL('../' + file, import.meta.url), 'utf8')
const script = new vm.Script(fromProject('Content/Pinewater/Web/pinewater.js'))

test('only known starting views can set game flags', () => {
  for (const [key, expected] of [
    ['river', []], ['pines', ['-ValleyPines']], ['lookout', ['-ValleyLookout']],
    ['meadow', ['-ValleyMeadow']], ['weather', ['-ValleyWeather']],
    ['fog', ['-ValleyFog']], ['broken', ['-ValleyBroken']], ['broken%20-ValleyFog', []], ['fog%20-ValleyWeather', []],
    ['weather%20-ValleyMeadow', []], ['WEATHER', []], ['meadow%20-GrassBlades', []], ['MEADOW', []],
    ['trails', ['-ValleyTrails']], ['trails%20-ValleyPines', []], ['TRAILS', []],
    ['river%20-ValleyPines', []], ['pines%20-ValleyLookout', []], ['constructor', []], ['unknown', []],
  ]) {
    const window = { ue: { shell: { register() {} } } }
    const document = { head: { append() {} }, currentScript: { src: 'https://localhost/pinewater.js' }, createElement: () => ({}) }
    const location = { search: '?scene=' + key + '&args=-ValleyLookout&check=1' }
    script.runInNewContext({ window, location, document, URL, URLSearchParams })
    assert.deepEqual(Array.from(window.ueExtraArgs), expected)
  }
})

test('Shipping ignores arbitrary link arguments and prepares both renderer tiers', () => {
  const ini = fromProject('Platforms/Wasm/Config/WasmEngine.ini')
  assert.match(ini, /^QueryArgs=Off$/m)
  assert.match(ini, /^PageArgs=.* -WebGPUSyncPipelines$/m)
  assert.match(ini, /^bTargetMobileDeferredTier=True$/m)
  assert.match(ini, /^bTargetDesktopTier=False$/m)
})
