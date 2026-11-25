#!/usr/bin/env node
// Thin CLI over the original Glass Ask Sign-in-with-ChatGPT flow.
import { randomUUID } from 'node:crypto';
import { spawn } from 'node:child_process';
import { signIn, refresh } from './openai-siwc-lib.mjs';

function emit(obj) {
  process.stdout.write(JSON.stringify(obj) + '\n');
}

function fail(message) {
  emit({ type: 'error', message });
  process.exit(1);
}

async function openBrowser(url) {
  emit({ type: 'login_url', url });
  spawn('xdg-open', [url], { stdio: 'ignore', detached: true }).unref();
}

const [cmd, ...rest] = process.argv.slice(2);
try {
  if (cmd === 'login') {
    const hostId = rest[0] || randomUUID();
    const account = await signIn({ hostId, previous: null, openBrowser });
    emit({
      type: 'login_ok',
      accessToken: account.access_token,
      refreshToken: account.refresh_token || '',
      expiresAt: account.expiresAt,
      clientId: account.clientId,
      email: account.email || '',
    });
  } else if (cmd === 'refresh') {
    const account = {
      clientId: rest[0],
      refresh_token: rest[1],
      access_token: rest[2] || '',
      expiresAt: Number(rest[3] || 0),
      email: rest[4] || '',
      scopes: ['chatgpt.tokens.use.direct', 'resource.invoke'],
    };
    if (!account.clientId || !account.refresh_token) fail('Missing clientId/refresh token.');
    const next = await refresh(account);
    emit({
      type: 'login_ok',
      accessToken: next.access_token,
      refreshToken: next.refresh_token || account.refresh_token,
      expiresAt: next.expiresAt,
      clientId: account.clientId,
      email: account.email,
    });
  } else {
    fail('Usage: openai-oauth.mjs login [hostId] | refresh <clientId> <refresh> …');
  }
} catch (error) {
  fail(error?.message || String(error));
}
