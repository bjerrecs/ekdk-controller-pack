// @ts-check
import { defineConfig } from 'astro/config';
import starlight from '@astrojs/starlight';

const repository = 'https://github.com/bjerrecs/ekdk-controller-pack';

export default defineConfig({
  site: 'https://bjerrecs.github.io',
  base: '/ekdk-controller-pack',
  integrations: [
    starlight({
      title: 'EKDK Controller Pack',
      description: 'Runways, approaches, wind and local procedures for Copenhagen FIR, inside EuroScope.',
      customCss: ['./src/styles/theme.css'],
      social: [{ icon: 'github', label: 'GitHub', href: repository }],
      editLink: { baseUrl: `${repository}/edit/main/docs/` },
      sidebar: [
        { label: 'Install and update', slug: 'install' },
        {
          label: 'Using it',
          items: [
            { label: 'The bar', slug: 'bar' },
            { label: 'The expanded panel', slug: 'panel' },
            { label: 'Approaches on the scope', slug: 'scope' },
            { label: 'Wind rose', slug: 'wind-rose' },
            { label: 'Ground layout', slug: 'ground' },
            { label: 'Procedures and notes', slug: 'notes' },
          ],
        },
        { label: 'Commands and settings', slug: 'commands' },
        { label: 'Data and sources', slug: 'data' },
        { label: 'Release notes', link: `${repository}/releases` },
      ],
    }),
  ],
});
