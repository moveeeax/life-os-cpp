import { describe, expect, it } from 'vitest';

// A module imports the shared kit, its own folder and src/bridges. A section of
// the base template (core/auth/, account/, admin/) imports the kit and its own folder.
// The kit imports neither. pages/, routes/ and shell/ compose the app and may
// import anything.
const sources = import.meta.glob<string>('../**/*.{ts,tsx}', {
  query: '?raw',
  import: 'default',
  eager: true,
});

const SHARED = /^(components|hooks|lib|shell\/kit|shell\/sections)(\/|$)/;

/** `../lib/a.ts` as the glob names it, to `lib/a.ts` under src. */
const underSrc = (key: string) =>
  key.startsWith('./') ? `modules/${key.slice(2)}` : key.replace(/^\.\.\//, '');

function imports(file: string, text: string): string[] {
  const found = text.matchAll(/(?:from|import|vi\.mock\()\s*\(?\s*'((?:@\/|\.)[^']*)'/g);
  return [...found].map(([, spec]) =>
    spec.startsWith('@/')
      ? spec.slice(2)
      : new URL(spec, `file:///${file}`).pathname.replace(/^\//, ''),
  );
}

function violations(): string[] {
  const out: string[] = [];
  for (const [key, text] of Object.entries(sources)) {
    const file = underSrc(key);
    const own = /^modules\/([a-z]+)\//.exec(file)?.[1];
    const section = /^core\/(auth|account|admin)\//.exec(file)?.[1];
    if (!own && !section && !SHARED.test(file)) continue;
    for (const target of imports(file, text)) {
      const allowed = own
        ? SHARED.test(target) || target.startsWith(`modules/${own}/`) || /^bridges\//.test(target)
        : section
          ? SHARED.test(target) || target.startsWith(`core/${section}/`)
          : !/^(modules|bridges|core)\//.test(target);
      if (!allowed) out.push(`${file} -> ${target}`);
    }
  }
  return out;
}

describe('frontend modules and sections', () => {
  it('import only the shared kit, their own folder and, for a module, the bridges', () => {
    expect(Object.keys(sources).length).toBeGreaterThan(300);
    expect(violations()).toEqual([]);
  });
});
