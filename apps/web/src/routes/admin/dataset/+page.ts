import { redirect } from '@sveltejs/kit';

/** Address before the public pages and the developer area were split. */
export const load = () => redirect(308, '/dev/dataset');
