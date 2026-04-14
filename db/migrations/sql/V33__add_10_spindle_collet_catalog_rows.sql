-- Добавляет 10 записей в public.spindle_collet_catalog
-- Распределение по типам:
-- - er_collet: 4
-- - sealed_er_collet: 3
-- - tap_collet: 3

INSERT INTO public.spindle_collet_catalog (
    name,
    child_type_id,
    collet_type,
    manufacturer_code,
    coolant_through,
    overall_length_mm,
    body_diameter_mm,
    clamping_length_mm,
    nominal_clamping_diameter_mm,
    clamping_diameter_min_mm,
    clamping_diameter_max_mm,
    collapse_range_mm,
    collet_series,
    sealing_capable,
    tap_square_size_mm,
    qty_on_stock,
    qty_in_use,
    notes,
    is_deleted
) VALUES
    ('Цанга ER16 D3', 22001, 'er_collet', 'ER16-03', false, 27.500, 17.000, 16.000, 3.000, 2.000, 3.000, 1.000, 'ER16', false, NULL, 18, 4, 'Стандартная ER16 цанга под хвостовик 3 мм', false),
    ('Цанга ER20 D6', 22001, 'er_collet', 'ER20-06', false, 31.500, 21.000, 19.000, 6.000, 5.000, 6.000, 1.000, 'ER20', false, NULL, 16, 3, 'Стандартная ER20 цанга под хвостовик 6 мм', false),
    ('Цанга ER32 D12', 22001, 'er_collet', 'ER32-12', false, 40.000, 33.000, 28.000, 12.000, 11.000, 12.000, 1.000, 'ER32', false, NULL, 12, 2, 'ER32 цанга для универсальной оснастки', false),
    ('Цанга ER40 D20', 22001, 'er_collet', 'ER40-20', false, 46.000, 41.000, 32.000, 20.000, 19.000, 20.000, 1.000, 'ER40', false, NULL, 9, 2, 'ER40 цанга под хвостовик 20 мм', false),
    ('Цанга ER16 герметичная D6', 22002, 'sealed_er_collet', 'ER16-SEAL-06', true, 27.500, 17.000, 16.000, 6.000, 6.000, 6.000, 0.000, 'ER16', true, NULL, 10, 2, 'Герметичная цанга для подачи СОЖ через инструмент', false),
    ('Цанга ER20 герметичная D8', 22002, 'sealed_er_collet', 'ER20-SEAL-08', true, 31.500, 21.000, 19.000, 8.000, 8.000, 8.000, 0.000, 'ER20', true, NULL, 8, 2, 'Герметичная ER20 цанга под фрезы 8 мм', false),
    ('Цанга ER32 герметичная D12', 22002, 'sealed_er_collet', 'ER32-SEAL-12', true, 40.000, 33.000, 28.000, 12.000, 12.000, 12.000, 0.000, 'ER32', true, NULL, 7, 1, 'Герметичная ER32 цанга для внутренней подачи СОЖ', false),
    ('Цанга для метчика ER16 M4', 22003, 'tap_collet', 'TAP-ER16-M4', false, 28.000, 17.000, 18.000, 4.500, 4.500, 4.500, 0.000, 'ER16', false, 3.400, 11, 3, 'Цанга для метчиков М4 с квадратом', false),
    ('Цанга для метчика ER20 M6', 22003, 'tap_collet', 'TAP-ER20-M6', false, 32.000, 21.000, 20.000, 6.200, 6.200, 6.200, 0.000, 'ER20', false, 4.900, 10, 2, 'Цанга для метчиков М6 с приводом по квадрату', false),
    ('Цанга для метчика ER32 M10', 22003, 'tap_collet', 'TAP-ER32-M10', false, 40.000, 33.000, 28.000, 10.500, 10.500, 10.500, 0.000, 'ER32', false, 8.000, 7, 1, 'Цанга для метчиков М10 под резьбонарезные операции', false);
