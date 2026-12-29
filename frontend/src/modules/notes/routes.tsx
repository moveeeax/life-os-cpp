import { lazyPage, shell, type RouteEntry } from '@/lib/routes';

const NotesPage = lazyPage(() => import('@/modules/notes/pages/List'), 'NotesPage');
const NoteEditorPage = lazyPage(() => import('@/modules/notes/pages/Editor'), 'NoteEditorPage');

export const routes: RouteEntry[] = [
  // ── Notes — any confirmed user; the module switch is the only gate ───────
  shell('/notes', <NotesPage />),
  shell('/notes/:id', <NoteEditorPage />),
];
