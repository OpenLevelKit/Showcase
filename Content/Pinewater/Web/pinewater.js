// Only allowlisted starting views can set Unreal flags. Runtime input stays in the game.
(() => {
  const views = new Map([
    ['river', ['River']],
    ['pines', ['Pines', '-ValleyPines']],
    ['lookout', ['Lookout', '-ValleyLookout']],
    ['trails', ['Trails', '-ValleyTrails']],
    ['meadow', ['Meadow', '-ValleyMeadow']],
    ['weather', ['Weather', '-ValleyWeather']],
    ['fog', ['River fog', '-ValleyFog']],
    ['broken', ['Broken cloud', '-ValleyBroken']],
  ])
  const view = new URLSearchParams(location.search).get('scene')
  const [title, ...args] = views.get(view) ?? views.get('river')
  window.ueExtraArgs = args
  document.title = title + ' · Pinewater Valley · OpenLevelKit'

  const style = document.createElement('link')
  style.rel = 'stylesheet'
  style.href = new URL('pinewater.css', document.currentScript.src)
  document.head.append(style)

  window.ue.shell.register({
    show(container) {
      const label = document.createElement('div')
      label.id = 'pinewater-title'
      label.textContent = title
      const brand = document.createElement('small')
      brand.textContent = 'OPENLEVELKIT   /   PINEWATER VALLEY'
      label.prepend(brand)
      container.append(label)
      document.getElementById('cover').setAttribute('aria-labelledby', label.id)
    },
  })
})()
