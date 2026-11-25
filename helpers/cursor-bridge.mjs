#!/usr/bin/env node
// Cursor bridge for GlassAsk: browser login + vision ask against the user's plan.
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { Agent, Cursor, JsonlLocalAgentStore } from '@cursor/sdk';

function emit(obj) {
  process.stdout.write(JSON.stringify(obj) + '\n');
}

function fail(message, code = 1) {
  emit({ type: 'error', message });
  process.exit(code);
}

async function login() {
  const result = await Cursor.auth.login({
    apiKeyName: 'GlassAsk',
    store: null, // GlassAsk keeps the key in Secret Service
    openBrowser: true,
    onLoginUrl: (url) => emit({ type: 'login_url', url }),
  });
  emit({
    type: 'login_ok',
    apiKey: result.apiKey,
    email: result.email ?? '',
    expiresAtMs: result.apiKeyExpiresAtMs,
  });
}

async function models(apiKey) {
  const list = await Cursor.models.list({ apiKey });
  const ids = [];
  for (const item of list ?? []) {
    const id = item?.model?.id ?? item?.id ?? item?.name;
    if (id) ids.push(String(id));
  }
  emit({ type: 'models', models: ids });
}

async function ask(apiKey, model, prompt, pngPath) {
  if (!fs.existsSync(pngPath)) fail(`Screenshot not found: ${pngPath}`);
  const png = fs.readFileSync(pngPath);
  const base64 = png.toString('base64');
  const storeDir = fs.mkdtempSync(path.join(os.tmpdir(), 'glassask-cursor-'));
  const store = new JsonlLocalAgentStore(storeDir);

  const systemHint =
    'You are GlassAsk on Omarchy. Answer only from the attached screenshot and the user question. '
    + 'Do not edit files, run shell commands, or use tools. Reply in plain text.';

  try {
    await using agent = await Agent.create({
      apiKey,
      model: { id: model || 'composer-2.5' },
      local: {
        cwd: storeDir,
        store,
        sandboxOptions: { enabled: true },
      },
    });

    const run = await agent.send({
      text: `${systemHint}\n\nUser question:\n${prompt}`,
      images: [{ data: base64, mimeType: 'image/png' }],
    });

    for await (const event of run.stream()) {
      if (event.type === 'assistant') {
        for (const block of event.message?.content ?? []) {
          if (block.type === 'text' && block.text) emit({ type: 'chunk', text: block.text });
        }
      } else if (event.type === 'tool_call' || event.type === 'tool_use') {
        // Tools should be rare under sandbox; ignore noise.
      }
    }

    const result = await run.wait();
    if (result.status === 'error') fail(result.error?.message || 'Cursor agent failed.');
    if (result.status === 'cancelled') fail('Cancelled.', 130);
    // Some runs only put the final text on result.result
    if (result.result && !process.stdout.writableEnded) {
      // Avoid duplicating if we already streamed the same text; still emit done.
    }
    emit({ type: 'done', status: result.status });
  } finally {
    fs.rmSync(storeDir, { recursive: true, force: true });
  }
}

const [cmd, ...rest] = process.argv.slice(2);
try {
  if (cmd === 'login') {
    await login();
  } else if (cmd === 'models') {
    const apiKey = rest[0] || process.env.CURSOR_API_KEY;
    if (!apiKey) fail('Missing Cursor API key.');
    await models(apiKey);
  } else if (cmd === 'ask') {
    const apiKey = rest[0] || process.env.CURSOR_API_KEY;
    const model = rest[1] || 'composer-2.5';
    const prompt = rest[2] || '';
    const pngPath = rest[3] || '';
    if (!apiKey) fail('Missing Cursor API key.');
    if (!prompt) fail('Missing prompt.');
    if (!pngPath) fail('Missing screenshot path.');
    await ask(apiKey, model, prompt, pngPath);
  } else {
    fail('Usage: cursor-bridge.mjs login | models <key> | ask <key> <model> <prompt> <png>');
  }
} catch (error) {
  fail(error?.message || String(error));
}
