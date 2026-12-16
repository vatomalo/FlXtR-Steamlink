'use strict';
const el = id => document.getElementById(id);
const session = new URL('.', location.href);
const say = message => { el('status').textContent = message; };

async function request(route, options) {
  const response = await fetch(new URL(route, session), options);
  const body = await response.text();
  if (!response.ok) throw Error(body || 'Session closed. Scan the TV code again.');
  return {body, pending: response.status === 202};
}

const post = (field, value) => request('', {
  method: 'POST',
  body: new URLSearchParams({[field]: value})
});

function rows(text) {
  return text.split('\n').filter(Boolean).map(line => {
    const tab = line.indexOf('\t');
    return {id: line.slice(0, tab), title: line.slice(tab + 1)};
  });
}

function addableSongs(songs, source) {
  return songs.map(song => {
    const li = document.createElement('li');
    li.className = 'song';
    const title = document.createElement('span');
    title.textContent = song.title;
    const button = document.createElement('button');
    button.textContent = 'Add';
    button.setAttribute('aria-label', 'Add ' + song.title);
    button.onclick = async () => {
      button.disabled = true;
      try {
        const {body} = await post('add', source + ':' + song.id);
        say(body);
        button.textContent = 'Added';
        await refreshQueue();
      } catch (error) {
        say(error.message);
      } finally {
        button.disabled = false;
      }
    };
    li.append(title, button);
    return li;
  });
}

let previousQueue = null;
async function refreshQueue() {
  const {body} = await request('queue');
  if (body === previousQueue) return;
  previousQueue = body;
  const songs = rows(body);
  el('queue').replaceChildren(...songs.map(song => {
    const li = document.createElement('li');
    li.textContent = song.title;
    return li;
  }));
  el('empty').hidden = songs.length > 0;
  el('count').textContent = songs.length ? '(' + songs.length + ')' : '';
}

el('search').onsubmit = async event => {
  event.preventDefault();
  const submit = el('submit');
  const query = el('query').value.trim();
  if (!query) return;
  submit.disabled = true;
  el('matches').hidden = true;
  say('Searching for karaoke videos…');
  try {
    const {body: ticket} = await post('search', query);
    if (!/^\d+$/.test(ticket)) throw Error('Search could not start.');
    let result;
    for (let poll = 0; poll < 32; poll++) {
      result = await request('results/' + ticket);
      if (!result.pending) break;
      await new Promise(resolve => setTimeout(resolve, 900));
    }
    if (result.pending) throw Error('Search timed out. Try again.');
    const songs = rows(result.body);
    say(songs.length ? '' : 'No videos found. Try a different song or artist.');
    el('matches').hidden = !songs.length;
    el('results').replaceChildren(...addableSongs(songs, ticket));
  } catch (error) {
    say(error.message);
  } finally {
    submit.disabled = false;
  }
};

async function watchQueue() {
  try {
    await refreshQueue();
  } catch (error) {
    if (!el('status').textContent) say(error.message);
  }
  setTimeout(watchQueue, 3000);
}
watchQueue();

request('setlist').then(({body}) => {
  const songs = rows(body);
  el('setlist').replaceChildren(...addableSongs(songs, 'setlist'));
  el('setlist-section').hidden = !songs.length;
}).catch(() => {});
