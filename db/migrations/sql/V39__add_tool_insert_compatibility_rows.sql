-- Добавляет записи совместимости токарных державок и пластин в public.tool_insert_compatibility_catalog
-- Каждая запись связывает державку (turning_holder) с пластиной (turning_insert) по имени
-- global_id определяется автоматически из таблиц каталогов

INSERT INTO public.tool_insert_compatibility_catalog (
    tool_global_id,
    insert_global_id,
    insert_role,
    seat_code,
    positions_count,
    is_preferred,
    compatibility_source,
    notes
)
SELECT
    thc.global_id AS tool_global_id,
    tic.global_id AS insert_global_id,
    'main' AS insert_role,
    NULL AS seat_code,
    1 AS positions_count,
    true AS is_preferred,
    'catalog' AS compatibility_source,
    thc.name || ' + ' || tic.name AS notes
FROM public.turning_holder_catalog thc
CROSS JOIN public.turning_insert_catalog tic
WHERE thc.name = 'Державка токарная наружная DCLNR 2525M12'
  AND tic.name = 'Пластина токарная CNMG 120408-PM GC4325'

UNION ALL

SELECT
    thc.global_id,
    tic.global_id,
    'main',
    NULL,
    1,
    true,
    'catalog',
    thc.name || ' + ' || tic.name
FROM public.turning_holder_catalog thc
CROSS JOIN public.turning_insert_catalog tic
WHERE thc.name = 'Державка токарная наружная PCLNR 2020K12'
  AND tic.name = 'Пластина токарная CNMG 120408-PR M4330'

UNION ALL

SELECT
    thc.global_id,
    tic.global_id,
    'main',
    NULL,
    1,
    true,
    'catalog',
    thc.name || ' + ' || tic.name
FROM public.turning_holder_catalog thc
CROSS JOIN public.turning_insert_catalog tic
WHERE thc.name = 'Державка токарная наружная SVVBN 2525M16'
  AND tic.name = 'Пластина токарная VNMG 160408-PM WPP10S'

UNION ALL

SELECT
    thc.global_id,
    tic.global_id,
    'main',
    NULL,
    1,
    true,
    'catalog',
    thc.name || ' + ' || tic.name
FROM public.turning_holder_catalog thc
CROSS JOIN public.turning_insert_catalog tic
WHERE thc.name = 'Державка токарная наружная MWLNR 2020K08'
  AND tic.name = 'Пластина токарная WNMG 080408-MM KCP25B'

UNION ALL

SELECT
    thc.global_id,
    tic.global_id,
    'main',
    NULL,
    1,
    true,
    'catalog',
    thc.name || ' + ' || tic.name
FROM public.turning_holder_catalog thc
CROSS JOIN public.turning_insert_catalog tic
WHERE thc.name = 'Оправка расточная A16R-SCLCR 09'
  AND tic.name = 'Пластина токарная CCMT 09T308-PM IC8250'

UNION ALL

SELECT
    thc.global_id,
    tic.global_id,
    'main',
    NULL,
    1,
    true,
    'catalog',
    thc.name || ' + ' || tic.name
FROM public.turning_holder_catalog thc
CROSS JOIN public.turning_insert_catalog tic
WHERE thc.name = 'Оправка расточная A20Q-SDUCR 11'
  AND tic.name = 'Пластина токарная DCMT 11T304-MM TT8115'

UNION ALL

SELECT
    thc.global_id,
    tic.global_id,
    'main',
    NULL,
    1,
    true,
    'catalog',
    thc.name || ' + ' || tic.name
FROM public.turning_holder_catalog thc
CROSS JOIN public.turning_insert_catalog tic
WHERE thc.name = 'Державка канавочная GHDL 25-4T24'
  AND tic.name = 'Пластина канавочная GIPA 4.00-0.40 IC808'

UNION ALL

SELECT
    thc.global_id,
    tic.global_id,
    'main',
    NULL,
    1,
    true,
    'catalog',
    thc.name || ' + ' || tic.name
FROM public.turning_holder_catalog thc
CROSS JOIN public.turning_insert_catalog tic
WHERE thc.name = 'Державка отрезная PCHR 25-6T30'
  AND tic.name = 'Пластина отрезная N123J2-0600-0004-CM GC1125'

UNION ALL

SELECT
    thc.global_id,
    tic.global_id,
    'main',
    NULL,
    1,
    true,
    'catalog',
    thc.name || ' + ' || tic.name
FROM public.turning_holder_catalog thc
CROSS JOIN public.turning_insert_catalog tic
WHERE thc.name = 'Державка резьбовая SER 2525 M22'
  AND tic.name = 'Пластина резьбовая 22ER 3.50 ISO VKX'

UNION ALL

SELECT
    thc.global_id,
    tic.global_id,
    'main',
    NULL,
    1,
    true,
    'catalog',
    thc.name || ' + ' || tic.name
FROM public.turning_holder_catalog thc
CROSS JOIN public.turning_insert_catalog tic
WHERE thc.name = 'Державка профильная PSDNN 2525M19'
  AND tic.name = 'Пластина токарная DNMG 150608-PR MP1501';
