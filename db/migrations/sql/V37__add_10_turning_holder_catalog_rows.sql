-- Добавляет 10 записей в public.turning_holder_catalog
-- Распределение по типам:
-- - external_turning_holder (наружные): 4
-- - boring_bar (расточные): 2
-- - grooving_holder (канавочные): 1
-- - parting_holder (отрезные): 1
-- - threading_holder (резьбовые): 1
-- - profiling_holder (профильные): 1

INSERT INTO public.turning_holder_catalog (
    name,
    child_type_id,
    holder_type,
    manufacturer_code,
    brand_id,
    mounting_type,
    clamping_system,
    hand,
    coolant_through,
    overall_length_mm,
    shank_height_mm,
    shank_width_mm,
    approach_angle_deg,
    insert_interface_code,
    internal_external,
    shank_diameter_mm,
    bar_diameter_mm,
    min_bore_diameter_mm,
    max_reach_mm,
    cutting_width_mm,
    max_cut_depth_mm,
    qty_on_stock,
    qty_in_use,
    notes,
    is_deleted
) VALUES
    ('Державка токарная наружная DCLNR 2525M12', 18001, 'external_turning_holder', 'DCLNR 2525M12', NULL, 'square_shank', 'lever_lock', 'right', false, 150.000, 25.000, 25.000, 95.000, 'CN12', 'external', NULL, NULL, NULL, NULL, NULL, NULL, 5, 2, 'Универсальная державка для наружного точения стали и чугуна', false),
    ('Державка токарная наружная PCLNR 2020K12', 18001, 'external_turning_holder', 'PCLNR 2020K12', NULL, 'square_shank', 'lever_lock', 'left', false, 125.000, 20.000, 20.000, 95.000, 'CN12', 'external', NULL, NULL, NULL, NULL, NULL, NULL, 4, 1, 'Левая державка для наружной обработки', false),
    ('Державка токарная наружная SVVBN 2525M16', 18001, 'external_turning_holder', 'SVVBN 2525M16', NULL, 'square_shank', 'top_clamp', 'right', true, 150.000, 25.000, 25.000, 107.500, 'VN16', 'external', NULL, NULL, NULL, NULL, NULL, NULL, 3, 1, 'С подачей СОЖ через державку, для чистовой обработки', false),
    ('Державка токарная наружная MWLNR 2020K08', 18001, 'external_turning_holder', 'MWLNR 2020K08', NULL, 'square_shank', 'wedge_clamp', 'right', false, 125.000, 20.000, 20.000, 95.000, 'WN08', 'external', NULL, NULL, NULL, NULL, NULL, NULL, 4, 1, 'Клиновой зажим для высокой стабильности пластины', false),
    ('Оправка расточная A16R-SCLCR 09', 18002, 'boring_bar', 'A16R-SCLCR 09', NULL, 'cylindrical_shank', 'screw_clamp', 'right', true, 200.000, NULL, NULL, 95.000, 'CC09', 'internal', 16.000, 16.000, 20.000, 120.000, NULL, NULL, 4, 1, 'Расточная оправка D16 для отверстий от 20 мм', false),
    ('Оправка расточная A20Q-SDUCR 11', 18002, 'boring_bar', 'A20Q-SDUCR 11', NULL, 'cylindrical_shank', 'screw_clamp', 'right', true, 250.000, NULL, NULL, 93.000, 'DC11', 'internal', 20.000, 20.000, 25.000, 150.000, NULL, NULL, 3, 1, 'Расточная оправка D20 с антивибрационной геометрией', false),
    ('Державка канавочная GHDL 25-4T24', 18003, 'grooving_holder', 'GHDL 25-4T24', NULL, 'square_shank', 'top_clamp', 'neutral', true, 150.000, 25.000, 25.000, 90.000, 'GI4.00', 'external', NULL, NULL, NULL, NULL, 4.000, 24.000, 5, 2, 'Державка для наружных и торцевых канавок', false),
    ('Державка отрезная PCHR 25-6T30', 18004, 'parting_holder', 'PCHR 25-6T30', NULL, 'square_shank', 'top_clamp', 'right', true, 150.000, 25.000, 25.000, 90.000, 'N6', 'external', NULL, NULL, NULL, NULL, 6.000, 30.000, 3, 1, 'Отрезная державка с увеличенной жесткостью', false),
    ('Державка резьбовая SER 2525 M22', 18005, 'threading_holder', 'SER 2525 M22', NULL, 'square_shank', 'top_clamp', 'right', false, 150.000, 25.000, 25.000, 90.000, '22ER', 'external', NULL, NULL, NULL, NULL, NULL, NULL, 4, 1, 'Державка для наружной метрической резьбы', false),
    ('Державка профильная PSDNN 2525M19', 18006, 'profiling_holder', 'PSDNN 2525M19', NULL, 'square_shank', 'pin_lock', 'right', false, 150.000, 25.000, 25.000, 62.500, 'DN19', 'external', NULL, NULL, NULL, NULL, NULL, NULL, 3, 1, 'Профильная державка для фасонной обработки', false);
