const film = document.querySelector('video');
const chapters = [...document.querySelectorAll('[data-start]')];
const message = document.querySelector('[role="status"]');

function showChapter() {
  const index = chapters.findLastIndex(item => Number(item.dataset.start) <= film.currentTime);
  chapters.forEach((button, position) => {
    button.setAttribute('aria-current', String(position === index));
  });
}

async function playChapter(button) {
  const seconds = Number(button.dataset.start);
  if (!Number.isFinite(seconds) || seconds < 0 || seconds >= film.duration) {
    message.textContent = '선택한 구간을 재생할 수 없습니다.';
    return;
  }
  message.textContent = '';
  film.currentTime = seconds;
  showChapter();
  try {
    await film.play();
  } catch (error) {
    if (error.name === 'AbortError') return;
    if (!['NotAllowedError', 'NotSupportedError'].includes(error.name)) throw error;
    message.textContent = '영상의 재생 버튼을 누르거나 아래 MP4 링크를 이용하세요.';
  }
}

chapters.forEach(button => button.addEventListener('click', () => playChapter(button)));
film.addEventListener('timeupdate', showChapter);
film.addEventListener('seeked', showChapter);
film.addEventListener('error', () => {
  message.textContent = '영상을 불러올 수 없습니다. MP4 링크를 이용하세요.';
});
showChapter();
