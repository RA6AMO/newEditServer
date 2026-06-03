-- Добавляет связи между объектами (инструментом) и интерфейсами в public.object_interface_binding
-- Используются инструменты из milling_tool_catalog (V30), drilling_tool_catalog и др.
-- Роль 'in' означает, что интерфейс инструмента входит в ответную часть (шпиндель/патрон)
-- Интерфейсы берутся из interface_catalog (V35)

-- Фрезы с хвостовиками под цанговый зажим ER
INSERT INTO public.object_interface_binding (
    owner_global_id,
    interface_id,
    role,
    is_primary,
    notes
)
SELECT
    mtc.global_id,
    ic.id,
    'in',
    true,
    'Хвостовик D12 входит в цангу ER32'
FROM public.milling_tool_catalog mtc
CROSS JOIN public.interface_catalog ic
WHERE mtc.name = 'Фреза концевая твердосплавная D12 Z4'
  AND ic.name = 'ER32'

UNION ALL

SELECT
    mtc.global_id,
    ic.id,
    'in',
    true,
    'Хвостовик D6 входит в цангу ER20'
FROM public.milling_tool_catalog mtc
CROSS JOIN public.interface_catalog ic
WHERE mtc.name = 'Фреза концевая твердосплавная D6 Z4'
  AND ic.name = 'ER20'

UNION ALL

SELECT
    mtc.global_id,
    ic.id,
    'in',
    true,
    'Хвостовик D20 входит в цангу ER40'
FROM public.milling_tool_catalog mtc
CROSS JOIN public.interface_catalog ic
WHERE mtc.name = 'Фреза концевая твердосплавная D20 Z4'
  AND ic.name = 'ER40'

UNION ALL

SELECT
    mtc.global_id,
    ic.id,
    'in',
    true,
    'Хвостовик D10 входит в цангу ER32'
FROM public.milling_tool_catalog mtc
CROSS JOIN public.interface_catalog ic
WHERE mtc.name = 'Фреза концевая твердосплавная D10 Z4'
  AND ic.name = 'ER32'

UNION ALL

SELECT
    mtc.global_id,
    ic.id,
    'in',
    true,
    'Хвостовик D16 входит в цангу ER40'
FROM public.milling_tool_catalog mtc
CROSS JOIN public.interface_catalog ic
WHERE mtc.name = 'Фреза концевая твердосплавная D16 Z4'
  AND ic.name = 'ER40'

UNION ALL

SELECT
    mtc.global_id,
    ic.id,
    'in',
    true,
    'Хвостовик D12 шаровой фрезы в ER32'
FROM public.milling_tool_catalog mtc
CROSS JOIN public.interface_catalog ic
WHERE mtc.name = 'Фреза шаровая твердосплавная D12 R6'
  AND ic.name = 'ER32'

UNION ALL

SELECT
    mtc.global_id,
    ic.id,
    'in',
    true,
    'Хвостовик D8 шаровой фрезы в ER20'
FROM public.milling_tool_catalog mtc
CROSS JOIN public.interface_catalog ic
WHERE mtc.name = 'Фреза шаровая твердосплавная D8 R4 Z4'
  AND ic.name = 'ER20'

UNION ALL

SELECT
    mtc.global_id,
    ic.id,
    'in',
    true,
    'Хвостовик D12 радиусной фрезы в ER32'
FROM public.milling_tool_catalog mtc
CROSS JOIN public.interface_catalog ic
WHERE mtc.name = 'Фреза радиусная твердосплавная D12 R1 Z4'
  AND ic.name = 'ER32'

UNION ALL

SELECT
    mtc.global_id,
    ic.id,
    'in',
    true,
    'Хвостовик D12 фасочной фрезы в ER32'
FROM public.milling_tool_catalog mtc
CROSS JOIN public.interface_catalog ic
WHERE mtc.name = 'Фреза фасочная твердосплавная 90° D12'
  AND ic.name = 'ER32'

UNION ALL

SELECT
    mtc.global_id,
    ic.id,
    'in',
    true,
    'Хвостовик D10 фрезы по алюминию в ER32'
FROM public.milling_tool_catalog mtc
CROSS JOIN public.interface_catalog ic
WHERE mtc.name = 'Фреза концевая твердосплавная по алюминию D10 Z3'
  AND ic.name = 'ER32';
