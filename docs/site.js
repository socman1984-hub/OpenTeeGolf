'use strict';

const menu = document.querySelector('#menu');
menu.hidden = false;
function setMenu(open) {
  menu.setAttribute('aria-expanded', String(open));
  menu.textContent = open ? 'Close' : 'Menu';
}
menu.addEventListener('click', () => setMenu(menu.getAttribute('aria-expanded') !== 'true'));
document.addEventListener('click', event => {
  if (!menu.contains(event.target)) setMenu(false);
});
document.addEventListener('keydown', event => {
  if (event.key === 'Escape' && menu.getAttribute('aria-expanded') === 'true') {
    setMenu(false);
    menu.focus();
  }
});
matchMedia('(max-width: 900px)').addEventListener('change', () => setMenu(false));

// Each group changes only its own preview. Keep the selected button in the tab order.
function connectChoices(group, select) {
  const buttons = [...group.querySelectorAll('button')];
  function activate(button) {
    buttons.forEach(item => item.setAttribute('aria-pressed', String(button === item)));
    select(button);
  }
  buttons.forEach(button => button.addEventListener('click', () => activate(button)));
  activate(buttons.find(button => button.getAttribute('aria-pressed') === 'true'));
}

for (const section of document.querySelectorAll('[data-scenes]')) {
  const photo = section.querySelector('.backdrop');
  const location = section.querySelector('.location');
  connectChoices(section.querySelector('[role=group]'), button => {
    if (location) {
      const thumb = button.querySelector('img');
      photo.src = thumb.src;
      photo.alt = thumb.alt;
      location.querySelector('strong').textContent = button.dataset.title;
      location.querySelector('small').textContent = button.dataset.place;
    } else {
      photo.src = 'img/ue-' + button.dataset.src + '.jpg';
      photo.alt = 'The second tee at Muirfield Village — ' + button.textContent;
    }
  });
}

const highlights = document.querySelector('.showcase');
if (highlights) {
  connectChoices(highlights.querySelector('.choices'), button => {
    for (const panel of highlights.querySelectorAll('article')) {
      panel.hidden = panel.id !== button.getAttribute('aria-controls');
    }
  });
}

// Direct links from the compatibility strip, older bookmarks and the release archive.
function showSection() {
  const section = document.getElementById(location.hash.slice(1));
  if (!section) return;
  if (section.matches('details')) section.open = true;
  if (section.matches('.showcase article')) {
    highlights.querySelector('[aria-controls="' + section.id + '"]').click();
    highlights.scrollIntoView();
  }
}
window.addEventListener('hashchange', showSection);
showSection();

// Allow a closed connection panel to be reopened even if the hash hasn't changed.
document.querySelectorAll('.hardware a').forEach(link => {
  link.addEventListener('click', () => {
    const target = document.getElementById(link.hash.slice(1));
    if (target.matches('details')) target.open = true;
  });
});

function setupViewer() {
  const dialog = document.createElement('dialog');
  if (!dialog.showModal) return;
  dialog.className = 'viewer';
  dialog.setAttribute('aria-label', 'Screenshot viewer');
  dialog.innerHTML = `
    <div>
      <a target="_blank" rel="noopener">Full size ↗</a>
      <span aria-live="polite"></span>
      <button aria-label="Previous screenshot">←</button>
      <button aria-label="Next screenshot">→</button>
      <button aria-label="Close" autofocus>×</button>
    </div>
    <img alt="">`;
  document.body.append(dialog);
  const [previous, next, close] = dialog.querySelectorAll('button');
  const images = [...document.querySelectorAll('[data-zoom], img.shot')];
  let current;
  function show(index) {
    current = (index + images.length) % images.length;
    const item = images[current];
    const img = dialog.querySelector('img');
    img.alt = item.alt || item.textContent;
    img.src = item.src || item.href;
    dialog.querySelector('a').href = img.src;
    dialog.querySelector('span').textContent = (current + 1) + ' / ' + images.length;
  }
  images.forEach((item, index) => {
    let trigger = item;
    if (item.matches('img')) {
      trigger = document.createElement('button');
      trigger.className = 'zoom';
      trigger.setAttribute('aria-label', 'Enlarge — ' + item.alt);
      item.replaceWith(trigger);
      trigger.append(item);
    }
    trigger.setAttribute('aria-haspopup', 'dialog');
    trigger.addEventListener('click', event => {
      event.preventDefault();
      show(index);
      dialog.showModal();
    });
  });
  previous.onclick = () => show(current - 1);
  next.onclick = () => show(current + 1);
  close.onclick = () => dialog.close();
  dialog.addEventListener('click', event => {
    if (event.target === dialog) dialog.close();
  });
  dialog.addEventListener('keydown', event => {
    if (event.key === 'ArrowLeft') previous.click();
    if (event.key === 'ArrowRight') next.click();
  });
}

if (document.querySelector('img.shot')) setupViewer();

// Both download buttons are ordinary release links until GitHub returns the installer.
async function loadReleases() {
  const response = await fetch('https://api.github.com/repos/socman1984-hub/BigSplashGolf/releases?per_page=30');
  if (!response.ok) return;
  const releases = (await response.json()).filter(release => !release.draft);
  const linux = releases.find(release => /^unreal-v.*-linux$/.test(release.tag_name));
  if (linux) {
    document.querySelector('#dl-linux').href = linux.html_url;
    document.querySelector('#dl-linux-v').textContent = linux.tag_name.slice(8, -6);
  }
  const windows = releases.find(release =>
    /^unreal-v/.test(release.tag_name) && !release.tag_name.endsWith('-linux') && !release.prerelease
  );
  if (!windows) return;
  const installer = windows.assets?.find(asset => /^(BigSplashGolf|OpenTeeGolf)-Setup-.*\.exe$/i.test(asset.name));
  document.querySelectorAll('[data-download]').forEach(link => {
    link.href = installer?.browser_download_url || windows.html_url;
  });
  const meta = ['v' + windows.tag_name.slice(8)];
  if (installer) meta.push(Math.round(installer.size / 1e6) + ' MB installer');
  if (windows.published_at) {
    meta.push(new Date(windows.published_at).toLocaleDateString('en-US', { dateStyle: 'medium' }));
  }
  document.querySelector('#release').textContent = meta.join(' · ');
  document.querySelector('#release-link').href = windows.html_url;
}

if (document.querySelector('[data-download]')) {
  loadReleases().catch(() => { /* Offline or rate limited. Keep the static links. */ });
}
