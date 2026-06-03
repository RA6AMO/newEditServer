-- Добавляет 10 записей в public.turning_insert_catalog
-- Распределение по типам:
-- - turning_insert (токарные общего назначения): 6
-- - grooving_insert (канавочные): 1
-- - parting_insert (отрезные): 1
-- - threading_insert (резьбовые): 1
-- - turning_insert для жаропрочных сплавов: 1

INSERT INTO public.turning_insert_catalog (
    name,
    cutting_materials,
    child_type_id,
    insert_type,
    iso_code,
    manufacturer_code,
    brand_id,
    application_group,
    chipbreaker_code,
    coating,
    internal_external,
    shape_code,
    relief_angle_code,
    tolerance_code,
    size_code,
    thickness_code,
    nose_radius_code,
    inscribed_circle_mm,
    insert_thickness_mm,
    cutting_edge_length_mm,
    nose_radius_mm,
    cutting_width_mm,
    max_cut_depth_mm,
    thread_profile,
    thread_pitch_min_mm,
    thread_pitch_max_mm,
    full_profile,
    qty_on_stock,
    qty_in_use,
    notes,
    tool_material,
    is_deleted
) VALUES
    ('Пластина токарная CNMG 120408-PM GC4325', 'Сталь углеродистая, Сталь легированная', 19001, 'turning_insert', 'CNMG 120408-PM', 'CNMG 120408-PM GC4325', NULL, 'P', 'PM', 'CVD TiCN+Al2O3+TiN', 'external', 'C', 'N', 'M', '12', '04', '08', 12.700, 4.760, 12.900, 0.800, NULL, NULL, NULL, NULL, NULL, NULL, 40, 10, 'Для чернового и получистового точения углеродистых сталей', 'Твердый сплав', false),
    ('Пластина токарная CNMG 120408-PR M4330', 'Нержавеющая сталь', 19001, 'turning_insert', 'CNMG 120408-PR', 'CNMG 120408-PR M4330', NULL, 'M', 'PR', 'PVD AlTiN', 'external', 'C', 'N', 'M', '12', '04', '08', 12.700, 4.760, 12.900, 0.800, NULL, NULL, NULL, NULL, NULL, NULL, 30, 7, 'Для получистового точения нержавеющих сталей', 'Твердый сплав', false),
    ('Пластина токарная VNMG 160408-PM WPP10S', 'Сталь углеродистая, Сталь легированная', 19001, 'turning_insert', 'VNMG 160408-PM', 'VNMG 160408-PM WPP10S', NULL, 'P', 'PM', 'CVD TiCN+Al2O3+TiN', 'external', 'V', 'N', 'M', '16', '04', '08', 9.525, 4.760, 16.600, 0.800, NULL, NULL, NULL, NULL, NULL, NULL, 25, 5, 'Пластина 35° для чистового и профильного точения', 'Твердый сплав', false),
    ('Пластина токарная WNMG 080408-MM KCP25B', 'Сталь углеродистая, Сталь легированная, Чугун', 19001, 'turning_insert', 'WNMG 080408-MM', 'WNMG 080408-MM KCP25B', NULL, 'P', 'MM', 'CVD TiCN+Al2O3', 'external', 'W', 'N', 'M', '08', '04', '08', 12.700, 4.760, 8.700, 0.800, NULL, NULL, NULL, NULL, NULL, NULL, 35, 8, 'Тригон 80° для наружного точения стали и чугуна', 'Твердый сплав', false),
    ('Пластина токарная CCMT 09T308-PM IC8250', 'Сталь углеродистая, Сталь легированная', 19001, 'turning_insert', 'CCMT 09T308-PM', 'CCMT 09T308-PM IC8250', NULL, 'P', 'PM', 'CVD TiCN+Al2O3+TiN', 'internal', 'C', 'C', 'M', '09', '03', '08', 9.525, 3.970, 9.700, 0.800, NULL, NULL, NULL, NULL, NULL, NULL, 30, 7, '80° ромб для расточки отверстий', 'Твердый сплав', false),
    ('Пластина токарная DCMT 11T304-MM TT8115', 'Нержавеющая сталь', 19001, 'turning_insert', 'DCMT 11T304-MM', 'DCMT 11T304-MM TT8115', NULL, 'M', 'MM', 'PVD TiAlN', 'internal', 'D', 'C', 'M', '11', '03', '04', 9.525, 3.970, 11.600, 0.400, NULL, NULL, NULL, NULL, NULL, NULL, 20, 4, '55° ромб для чистовой расточки нержавеющих сталей', 'Твердый сплав', false),
    ('Пластина канавочная GIPA 4.00-0.40 IC808', 'Сталь углеродистая, Сталь легированная, Нержавеющая сталь', 19002, 'grooving_insert', NULL, 'GIPA 4.00-0.40 IC808', NULL, 'P', 'GP', 'PVD TiAlN', 'external', NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, 4.000, 24.000, NULL, NULL, NULL, NULL, 45, 10, 'Пластина для наружных канавок шириной 4 мм', 'Твердый сплав', false),
    ('Пластина отрезная N123J2-0600-0004-CM GC1125', 'Сталь углеродистая, Сталь легированная, Нержавеющая сталь', 19003, 'parting_insert', NULL, 'N123J2-0600-0004-CM GC1125', NULL, 'P', 'CM', 'PVD TiAlN', 'external', NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, 6.000, 30.000, NULL, NULL, NULL, NULL, 20, 5, 'Отрезная пластина шириной 6 мм', 'Твердый сплав', false),
    ('Пластина резьбовая 22ER 3.50 ISO VKX', 'Сталь углеродистая, Сталь легированная, Нержавеющая сталь', 19004, 'threading_insert', NULL, '22ER 3.50 ISO VKX', NULL, 'P', NULL, 'PVD TiN', 'external', NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, 22.000, NULL, NULL, NULL, 'metric_60', 3.500, 3.500, false, 15, 3, 'Пластина для нарезания метрической резьбы ISO с шагом 3.5 мм', 'Твердый сплав', false),
    ('Пластина токарная DNMG 150608-PR MP1501', 'Жаропрочные сплавы, Титановые сплавы', 19001, 'turning_insert', 'DNMG 150608-PR', 'DNMG 150608-PR MP1501', NULL, 'S', 'PR', 'PVD AlCrN', 'external', 'D', 'N', 'M', '15', '06', '08', 12.700, 6.350, 15.500, 0.800, NULL, NULL, NULL, NULL, NULL, NULL, 18, 4, 'Пластина 55° для обработки жаропрочных и титановых сплавов', 'Твердый сплав', false);
