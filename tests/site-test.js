import assert from 'node:assert/strict';
import {readFileSync, existsSync} from 'node:fs';
import test from 'node:test';
import vm from 'node:vm';

const html = readFileSync('site/index.html', 'utf8');
const script = readFileSync('site/player.js', 'utf8');
const points = [...html.matchAll(/data-start="(\d+)"/g)].map(m => m[1]);

function player() {
  const events = {};
  const status = {};
  const video = {
    currentTime: 0, duration: 200, played: false,
    play() { this.played = true; },
    addEventListener(name, fn) { events[name] = fn; },
  };
  const buttons = points.map(start => ({
    dataset: {start},
    addEventListener(name, fn) { this[name] = fn; },
    setAttribute(key, value) { this[key] = value; },
  }));
  const document = {
    querySelector: key => key === 'video' ? video : status,
    querySelectorAll: () => buttons,
  };
  vm.runInNewContext(script, {document});
  return {buttons, status, video, events};
}

test('장면 선택과 직접 탐색에 맞춰 현재 구간이 바뀐다', async () => {
  const {buttons, video, events} = player();
  assert.equal(buttons.length, 6);
  for (const button of buttons) {
    await button.click();
    assert.equal(video.currentTime, Number(button.dataset.start));
    assert.equal(button['aria-current'], 'true');
    assert.equal(buttons.filter(b => b['aria-current'] === 'true').length, 1);
  }
  assert.equal(video.played, true);
  video.currentTime = 1;
  events.seeked();
  assert.equal(buttons[0]['aria-current'], 'true');
});

test('범위 밖의 재생 요청을 거부하고 로딩 오류를 안내한다', async () => {
  const {buttons, status, video, events} = player();
  video.duration = 2;
  await buttons[1].click();
  assert.equal(video.played, false);
  assert.match(status.textContent, /재생할 수 없습니다/);
  events.error();
  assert.match(status.textContent, /MP4/);
});

test('영상과 문서의 로컬 링크는 게시 파일을 가리킨다', () => {
  for (const [, path] of html.matchAll(/(?:href|poster|src)="\.\/([^"]+)"/g)) {
    assert.ok(existsSync(path.startsWith('media/') ? path : 'site/' + path), path);
  }
  for (const [, path] of readFileSync('README.md', 'utf8').matchAll(/\]\(([^)]+)\)/g)) {
    if (!path.startsWith('https://')) assert.ok(existsSync(path), path);
  }
});
