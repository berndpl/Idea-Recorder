// The Buy page: would you buy it, which one, what would it be worth, and where to write. Nothing is chosen for the visitor,
// and what they left open is not sent. Sent to the form's data-endpoint at
// Forminit, whose field names say what they hold: forminit.com/setup.md. With no
// endpoint set, a page served from this computer keeps the answer in the browser (localStorage "buy-interest") for testing; a
// published page says that it did not go through, rather than thanking for an answer nobody gets.
const form = document.getElementById('ask');
// Back leads to the page the visitor came from: the simulator, or else the site's front page as written in buy.html.
if (/\/simulator\.html([?#]|$)/.test(document.referrer)) for (const a of document.querySelectorAll('[data-back]')) a.href = 'simulator.html';
const price = document.getElementById('price');
const amount = document.getElementById('amount');
const email = document.getElementById('email');
const fine = document.getElementById('fine');
const worth = document.getElementById('worth');

let priced = false;                                    // true once the visitor has set a price, also if it is $0
function showPrice() {
  const v = Number(price.value);
  priced = true;
  worth.classList.remove('unset');
  amount.textContent = v >= Number(price.max) ? `$${v}+` : `$${v}`;
  price.setAttribute('aria-valuetext', amount.textContent);
  price.style.setProperty('--p', `${(v / Number(price.max)) * 100}%`);
}
price.addEventListener('input', showPrice);
// The slider starts at $0, so choosing $0 is no change and no "input": a click on it, or a key that leads to $0, sets it.
price.addEventListener('click', showPrice);
price.addEventListener('keydown', (e) => { if (['Home', 'ArrowLeft', 'ArrowDown', 'PageDown'].includes(e.key) && Number(price.value) === 0) showPrice(); });

// "No": the price is still asked, but it matters less.
for (const r of form.elements.would) r.addEventListener('change', () => {
  worth.classList.toggle('off', form.elements.would.value === 'no');
  form.querySelector('.would').classList.remove('missing');
  if (fine.classList.contains('error')) calm();
});

function calm() {
  email.removeAttribute('aria-invalid');
  fine.classList.remove('error');
  fine.textContent = 'Only to tell you about the Recorder. No newsletter.';
}
email.addEventListener('input', calm);

const local = ['localhost', '127.0.0.1', '[::1]'].includes(location.hostname);

// Visits and sent answers, counted so that the two can be compared: no cookie, and never what was answered. The parameters are those
// GoatCounter documents at goatcounter.com/help/pixel. Visits on this computer and by automated browsers are left out.
const counter = form.dataset.counter;
document.getElementById('counted').hidden = !counter;
function count(path, event = false) {
  if (!counter || local || navigator.webdriver) return;
  const about = new URLSearchParams({ p: path, t: document.title, r: document.referrer, rnd: Math.random().toString(36).slice(2, 7) });
  if (event) about.set('e', 'true');
  try { navigator.sendBeacon(`${counter}?${about}`); } catch { /* counting never gets in the way of the form */ }
}
count('/buy');

function fail(text) {
  fine.classList.add('error');
  fine.textContent = text;
}

// Forminit's error codes that a visitor can do something about: one answer per 5 seconds from one address, and a monthly limit.
const PROBLEMS = {
  TOO_MANY_REQUESTS: 'Please wait a few seconds and try again.',
  LIMIT_EXPIRED: 'No more answers fit this month. Please try again next month.',
  FI_SCHEMA_FORMAT_EMAIL: 'That address doesn\u2019t look right.',
};
let sending = false;                                   // the disabled button alone does not stop a second Enter
form.addEventListener('submit', async (e) => {
  e.preventDefault();
  if (sending) return;
  const would = form.elements.would.value, which = form.elements.which.value;
  if (!would) {
    form.querySelector('.would').classList.add('missing');       // the message is below, maybe out of sight
    fail('Please choose Yes, Maybe or No first.');
    form.elements.would[0].focus();
    return;
  }
  const address = email.value.trim();
  if (address && !email.checkValidity()) {
    email.setAttribute('aria-invalid', 'true');
    fail('That address doesn\u2019t look right.');
    email.focus();
    return;
  }
  const answer = { would };
  if (which) answer.which = which;
  if (priced) answer.worth = Number(price.value);
  if (address) answer.email = address;
  const button = form.querySelector('button[type="submit"]');
  sending = true;
  button.disabled = true;
  try {
    const endpoint = form.dataset.endpoint;
    if (document.getElementById('trap').value) { /* a spam program: it gets its thanks, and nothing is sent */ }
    else if (endpoint) {
      const fields = new URLSearchParams({ 'fi-radio-would': would });
      if (which) fields.set('fi-radio-which', which);
      if (priced) fields.set('fi-number-worth', answer.worth);
      if (address) fields.set('fi-sender-email', address);
      const res = await fetch(endpoint, { method: 'POST', headers: { Accept: 'application/json' }, body: fields });
      const reply = await res.json();                   // errors come with status 200 too; only the reply tells
      if (reply.success !== true || typeof reply.submission?.hashId !== 'string') throw new Error(reply.error || res.status);
    } else if (local) {
      const kept = JSON.parse(localStorage.getItem('buy-interest') || '[]');
      kept.push({ ...answer, at: new Date().toISOString() });
      localStorage.setItem('buy-interest', JSON.stringify(kept));
    } else throw new Error('no endpoint');
    if (!document.getElementById('trap').value) count('buy-answer', true);
    document.getElementById('next').textContent = address ? 'I\u2019ll write when there\u2019s something to buy.' : 'Your answer helps decide whether it will be made.';
    form.classList.add('done');
    document.getElementById('thanks').hidden = false;
  } catch (error) {
    console.error('Buy form:', error);
    fail(PROBLEMS[error.message] || 'That didn\u2019t go through. Please try again.');
    sending = false;                                   // only now: a saved answer is not sent again
    button.disabled = false;
  }
});
